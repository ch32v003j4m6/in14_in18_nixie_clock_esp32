int getSlotValue(byte slotIdx)
{
  byte dropdownIdx = mydata.autoshow_select[slotIdx];
  if (dropdownIdx == 0) {
    log_add('D', "GETVAL slot=%d dropdown=0 sensor=none value=0", slotIdx);
    return 0;
  }

  if (dropdownIdx >= sizeof(autoshow_value_map)) {
    log_add('W', "GETVAL slot=%d dropdown=%d invalid", slotIdx, dropdownIdx);
    return 0;
  }

  byte source = autoshow_value_map[dropdownIdx];
  int value = 0;
  if (source >= AUTOSHOW_SRC_NRD_BASE && source < AUTOSHOW_SRC_NRD_BASE + NAROD_MAX) {
    value = nrd_values[source - AUTOSHOW_SRC_NRD_BASE];
  } else {
    switch (source) {
      case AUTOSHOW_SRC_OWM_TEMP: value = (int)optemperature; break;
      case AUTOSHOW_SRC_OWM_PRESS: value = (int)oppressure; break;
      case AUTOSHOW_SRC_OWM_HUM: value = (int)ophumidity; break;
      case AUTOSHOW_SRC_BTC: value = (int)pricebtc; break;
      case AUTOSHOW_SRC_ETH: value = (int)priceeth; break;
      case AUTOSHOW_SRC_USD_RUB: value = (int)usdRubRate; break;
      case AUTOSHOW_SRC_DATE: value = dayOfMonth * 10000 + (month + 1) * 100 + year; break;
      default: value = 0; break;
    }
  }

  log_add('D', "GETVAL slot=%d dropdown=%d source=%d value=%d", slotIdx, dropdownIdx, source, value);
  return value;
}

byte getConfiguredSlotCount()
{
  byte slots = mydata.autoshow_slots;
  if (slots > 5) slots = 5;
  return slots;
}

void prepareDisplayTarget(byte targetDisplay)
{
  if (targetDisplay == 0) {
    newhour = hour;
    newminute = minute;
    newsecond = second;
    SetNixieBufer();
    log_add('S', "TARGET time new=%02d:%02d:%02d", newhour, newminute, newsecond);
    return;
  }

  byte slots = getConfiguredSlotCount();
  if (targetDisplay < 1 || targetDisplay > slots) {
    log_add('W', "TARGET invalid display=%d slots=%d", targetDisplay, slots);
    targetDisplay = 0;
    newhour = hour;
    newminute = minute;
    newsecond = second;
    SetNixieBufer();
    return;
  }

  int raw_val = getSlotValue(targetDisplay);
  sensorDisplayValue = raw_val;
  int abs_val = abs(raw_val);
  sensorDisplayDigits = 1;
  int tmp_val = abs_val;
  while (tmp_val >= 10 && sensorDisplayDigits < 6) {
    tmp_val /= 10;
    sensorDisplayDigits++;
  }
  byte sel = mydata.autoshow_select[targetDisplay];
  if (sel < sizeof(autoshow_value_map) && autoshow_value_map[sel] == AUTOSHOW_SRC_DATE)
    sensorDisplayDigits = 6;   // ДД.ММ.ГГ всегда 6 цифр: 01.05.26, а не 1.05.26 со сдвигом
  newhour = 0;
  newminute = 0;
  newsecond = 0;

  log_add('S', "TARGET sensor slot=%d dropdown=%d raw=%d digits=%d hold=%d",
          targetDisplay, mydata.autoshow_select[targetDisplay], raw_val,
          sensorDisplayDigits, mydata.autoshow_select_sec[targetDisplay]);
}

// Сторожевой таймер loop1: задача замерла (индикатор стоит, веб-интерфейс не отвечает) — перезагрузка,
// а не зависание до выключения питания. Самые долгие законные действия в loop1 — прошивка по сети
// (сбрасывает таймер сама, ota.h, web_server.h) и сканирование WiFi (несколько секунд)
#define LOOP1_WDT_S 60

  void loop1 (void* pvParameters) {
  esp_task_wdt_init(LOOP1_WDT_S, true);   // общий таймер ядра (5 с) — дольше: он же следит за простоем ядра 0
  esp_task_wdt_add(NULL);
  while (1) {
    esp_task_wdt_reset();
    ArduinoOTA.handle();
    ui.tick();
    settingsTick();
    if (repart_request) {   // переразметка флеша с вкладки «Инфо» (repart.h)
      repart_request = false;
      delay(500);           // дать странице получить ответ
      ui.tick();
      settingsWriteNow();
      esp_task_wdt_delete(NULL);   // переразметку не прерывать
      repartRun();          // при успехе перезагружает часы
      esp_task_wdt_add(NULL);
    }

    // метки времени пишет loop2 на другом ядре: читаем их до millis(), иначе now_ms может оказаться
    // меньше метки и разность «перевернётся» в ~4e9 (будильник оборвётся)
    unsigned long note_ms = alarm_note_start_ms;
    unsigned long hb_ms = loop2_heartbeat_ms;
    unsigned long now_ms = millis();
    if (alarm_state == ALARM_PLAYING) {
      if (now_ms - note_ms > 5000UL
          || (alarm_play_duration > 0
              && now_ms - alarm_start_ms >= (unsigned long)alarm_play_duration * 1000UL)) {
        ledcWriteTone(BUZZER_CHANNEL, 0);
        ledcWrite(BUZZER_CHANNEL, 0);
        alarm_state = ALARM_DONE;
      }
    }
    if (hb_ms > 0 && now_ms - hb_ms > 10000UL) {
      ledcWriteTone(BUZZER_CHANNEL, 0);
      ledcWrite(BUZZER_CHANNEL, 0);
      if (alarm_state == ALARM_PLAYING) alarm_state = ALARM_DONE;
    }

#ifdef NIXIE_PWM
    {
      // анимация яркости ламп (эффект цифр «Анимация яркости», режим — mydata.anim_mode):
      // только в режиме времени; вход и выход плавные (npwmTask)
      bool want = effects == 4 && displayState == MODE_TIME && display == 0 && timeon &&
                  !clean_active && !offtime_active && time_synced;
      banimWanted = want;
      if (want) banimFastStop = false;
      if (want && !npwmActive) {
        npwmActive = true;
        xTaskNotifyGive(npwmTaskHandle);
      }
    }
#endif
#ifdef CATHODE_CLEAN
    cathodeCleanTick(now_ms);   // тренировка катодов: по расписанию или из веб-интерфейса
#endif
    // расписания — только по настоящему времени: до синхронизации часы идут от 23:22
    bool was_offtime = offtime_active;
    offtime_active = !clean_active && mydata.offtime_enable && time_synced && time_in_range(hour, minute, mydata.offtime_start_h, mydata.offtime_start_m, mydata.offtime_end_h, mydata.offtime_end_m);
    if (offtime_active) {
      ledcWrite(PWM_CHANNEL, nixiePwmValue(0));
      if (!was_offtime) {
        // на время отключения автопоказ останавливается, после включения — сразу время
        SwitchDisplayTimer.stop();
        displayState = MODE_TIME;
        display = 0;
        off_effects = 0;
        on_effects = 0;
        timeon = true;
      }
    }

  if (mydata.reboot_enable && time_synced && hour == mydata.reboot_hour && minute == mydata.reboot_minute && second == 0) {
    log_add('I', "Scheduled reboot");
    settingsWriteNow();
    delay(100);
    ESP.restart();
  }

  byte slots = getConfiguredSlotCount();

  if (!offtime_active && !clean_active && mydata.autoshow_switch && slots > 0 && displayState == MODE_TIME && display == 0 &&
      off_effects == 0 && on_effects == 0 && !SwitchDisplayTimer.isRunning()) {
    startHoldTimerForCurrentDisplay();
  }

  if (!mydata.autoshow_switch && SwitchDisplayTimer.isRunning()) {
    SwitchDisplayTimer.stop();
    log_add('S', "AUTOSHOW disabled, timer stopped st=%s disp=%d", modeStateName(displayState), display);
    if (displayState == MODE_SENSOR_HOLD && display > 0) {
      // автопоказ выключили, пока на лампах датчик — вернуться к времени, иначе датчик останется до перезагрузки
      byte fromDisplay = display;
      prepareDisplayTarget(0);
      beginModeOffTransition(fromDisplay, 0, MODE_SENSOR_OFF);
    }
  }

  if (!offtime_active && !clean_active && mydata.autoshow_switch && SwitchDisplayTimer.isReady()) {
    uint32_t elapsed = (millis() - modeHoldStarted) / 1000UL;
    log_add('S', "HOLD_TIMER_READY st=%s disp=%d slots=%d elapsed=%lu off=%d on=%d C=%d",
            modeStateName(displayState), display, slots, (unsigned long)elapsed, off_effects, on_effects, Counter);

    if (displayState == MODE_TIME && display == 0 && slots > 0) {
      byte target = 1;
      prepareDisplayTarget(target);
      log_add('S', "SEQ TIME_HOLD -> TIME_OFF -> SENSOR%d_ON", target);
      beginModeOffTransition(0, target, MODE_TIME_OFF);
    } else if (displayState == MODE_SENSOR_HOLD && display >= 1 && display <= slots) {
      byte fromDisplay = display;
      byte target = fromDisplay + 1;
      if (target > slots) target = 0;
      prepareDisplayTarget(target);
      log_add('S', "SEQ SENSOR%d_HOLD -> SENSOR_OFF -> %s", fromDisplay, target == 0 ? "TIME_ON" : "SENSOR_ON");
      beginModeOffTransition(fromDisplay, target, MODE_SENSOR_OFF);
    } else if (displayState == MODE_SENSOR_HOLD && display > 0) {
      // слот удалили, пока он показывался — возвращаемся к времени
      byte fromDisplay = display;
      log_add('W', "HOLD_TIMER_READY slot %d gone (slots=%d) -> TIME", fromDisplay, slots);
      prepareDisplayTarget(0);
      beginModeOffTransition(fromDisplay, 0, MODE_SENSOR_OFF);
    } else {
      log_add('W', "HOLD_TIMER_READY ignored st=%s disp=%d slots=%d", modeStateName(displayState), display, slots);
      SwitchDisplayTimer.stop();
    }
  }

  if (clean_active) {
    UpdateDisplay();   // цифры и символы выставил cathodeCleanTick
  } else if (!offtime_active) {
  static int lastCrossFadeSecond = -1;
  if (displayState == MODE_TIME && display == 0 && timeon) {
    if (mydata.seconds_switch) {
      switch (effects) {
        case 1:
          newhour = hour;
          newminute = minute;
          newsecond = second;
          SetNixieBufer();
          SwitchNumbers();
          break;
        case 2:
          if (lastCrossFadeSecond != second) {
            lastCrossFadeSecond = second;
            CrossFade();
          } else {
            SetNixie();
          }
          break;
        case 3:
          if (lastCrossFadeSecond != second) {
            lastCrossFadeSecond = second;
            FadeDigits();
          } else {
            SetNixie();
          }
          break;
        default:
          SetNixie();
          break;
      }
    } else {
      SetNixie();
    }
  }

        lamp_celsius_hv31 = false;
  lamp_percent_hv32 = false;
  lamp_dot_hv31 = false;
  lamp_plus_hv32 = false;
  if (display > 0 && off_effects == 0 && on_effects == 0) {
    byte sel = mydata.autoshow_select[display];
    byte source = sel < sizeof(autoshow_value_map) ? autoshow_value_map[sel] : AUTOSHOW_SRC_NONE;
    if (source == AUTOSHOW_SRC_OWM_TEMP) {
      lamp_celsius_hv31 = true;
      if (sensorDisplayValue >= 0) {
        lamp_plus_hv32 = true;
      } else {
        lamp_dot_hv31 = true;
      }
    }
    else if (source == AUTOSHOW_SRC_OWM_HUM) lamp_percent_hv32 = true;
    else if (source >= AUTOSHOW_SRC_NRD_BASE && source < AUTOSHOW_SRC_NRD_BASE + NAROD_MAX) {
      byte kind = nrd_kind[source - AUTOSHOW_SRC_NRD_BASE];   // вид датчика определён при опросе narodmon
      if (kind == NK_TEMP) {
        lamp_celsius_hv31 = true;
        if (sensorDisplayValue >= 0) lamp_plus_hv32 = true;
        else lamp_dot_hv31 = true;
      } else if (kind == NK_HUM) lamp_percent_hv32 = true;
    }
  }
  UpdateDisplay();
  switch_effects();
  }

  uint32_t ticks = 0;
  portENTER_CRITICAL(&secondTimerMux);
  ticks = second_ticks;
  second_ticks = 0;
  portEXIT_CRITICAL(&secondTimerMux);
  timeKeepSave();   // время переживёт программную перезагрузку (ntp_time.h)
  if (time_synced) {
    // системные часы (SNTP и часовой пояс): новая секунда — когда они её сменили,
    // поэтому смена цифр совпадает с началом секунды точнее, чем по своему таймеру
    static time_t lastEpoch = 0;
    time_t nowT = time(nullptr);
    ticks = (nowT != lastEpoch) ? 1 : 0;
    if (ticks) {
      lastEpoch = nowT;
      struct tm t;
      localtime_r(&nowT, &t);
      hour = t.tm_hour;
      minute = t.tm_min;
      second = t.tm_sec;
      dayOfMonth = t.tm_mday;
      month = t.tm_mon;
      year = t.tm_year % 100;
    }
  } else {
    for (uint32_t k = 0; k < ticks; k++) calculateTime();   // до синхронизации — от секундного таймера
  }
  if (ticks > 0) {
#ifdef NIXIE_PWM
    portENTER_CRITICAL(&npwmMux);   // волна стартует с началом секунды
    banimSecUs = micros();
    banimSecond = second;
    banimSecSeq++;
    portEXIT_CRITICAL(&npwmMux);
    if (second == 0 && npwmActive && (npwmLateMax > 1500 || npwmTimeouts)) {   // раз в минуту, если были сбои
      log_add('W', "NPWM: late max %u us at :%02u, lost alarms %u", (unsigned)npwmLateMax, (unsigned)npwmLateSec, (unsigned)npwmTimeouts);
    }
    if (second == 0) { npwmLateMax = 0; npwmTimeouts = 0; }
#endif

    if (display == 0 && timeon) {
      if (second % 2 == 0) {
        dmoove = 0;
        dmooveright = true;
        dmooveleft = false;
      } else {
        dmoove = 11;
        dmooveright = false;
        dmooveleft = true;
      }
      DotTimer.reset();
    }

    {
  static byte rotateCounter = 0;
  if (mydata.anim_change == 0) {
    byte interval = mydata.anim_change_sec;
    if (interval == 0) interval = 30;
    rotateCounter++;
    if (rotateCounter >= interval) {
      rotateCounter = 0;
      effects++;
      if (effects >= DIGIT_EFFECTS) effects = 0;
      log_add('D', "EFF cycle: (int=%ds)", effects, interval);
    }
  } else {
    rotateCounter = 0;
    byte target;
    switch (mydata.anim_change) {
      case 1: target = 0; break;
      case 2: target = 1; break;
      case 3: target = 2; break;
      case 4: target = 3; break;
      case 5: target = 4; break;
      default: target = effects; break;
    }
    if (target != effects) {
      effects = target;
      log_add('D', "EFF set: (mode=%d)", effects, mydata.anim_change);
    }
  }
}

    uint32_t holdElapsed = SwitchDisplayTimer.isRunning() ? ((millis() - modeHoldStarted) / 1000UL) : 0;
    log_add('T', "SEC %02d:%02d:%02d st=%s disp=%d to=%d fx=%d off=%d on=%d C=%d hold=%lu/%d run=%d",
            hour, minute, second, modeStateName(displayState), display, timeon, effects,
            off_effects, on_effects, Counter, (unsigned long)holdElapsed,
            display == 0 ? mydata.autoshow_min : mydata.autoshow_select_sec[display],
            SwitchDisplayTimer.isRunning());
  }

  if (SensorSelectTimer.isReady()) {
    rebuildSensorsAutoShowSelect();
  }

  wifiService();   // подключение к WiFi, своя точка доступа (wifi_conn.h)

  // синхронизация времени (SNTP) — в фоне, запуск и журнал — networkTask, см. ntpService()

    vTaskDelay(1);
  }
}

void loop()
{
 
}
