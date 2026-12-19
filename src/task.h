void getTemp2(byte i);
void narodmonUpdate(bool force = false);
void updateCryptoRates();

static byte hue = 0;
static int idex = 0;
static int bouncedirection = 0;
static int phase = 0;
static byte fire_heat[LEDS_COUNT];
static int ball_pos[3];
static int ball_speed[3];
static byte ball_init = 0;
static uint32_t ws2812_last_random_tick = 0;
static byte ws2812_rand_anim = 1;
static byte buzzer_note_idx = 0;
static byte buzzer_last_hour = 255;
static byte buzzer_last_minute = 255;
#define BUZZER_MELODY_COUNT 14
static const MelodyNote buzzer_double[] = {
  {2500, 60}, {0, 20}, {2500, 70}, {0, 0}
};
static const MelodyNote buzzer_triple[] = {
  {2200, 45}, {0, 10}, {2800, 45}, {0, 10}, {2200, 40}, {0, 0}
};
static const MelodyNote buzzer_up[] = {
  {1800, 45}, {0, 10}, {2400, 45}, {0, 10}, {3200, 40}, {0, 0}
};
static const MelodyNote buzzer_down[] = {
  {3200, 45}, {0, 10}, {2400, 45}, {0, 10}, {1800, 40}, {0, 0}
};
static const MelodyNote buzzer_siren[] = {
  {1800, 35}, {2400, 35}, {3000, 35}, {2400, 20}, {1800, 25}, {0, 0}
};
static const MelodyNote buzzer_short[] = {
  {3000, 150}, {0, 0}
};
// Длительности — при «Длительности» 150 мс (масштаб 1:1); частоты 1.5–4.2 кГц — там пьезозуммер звучит громче всего
// Сигналы точного времени: пять коротких «пи» и длинный
static const MelodyNote buzzer_pips[] = {
  {2000, 60}, {0, 140}, {2000, 60}, {0, 140}, {2000, 60}, {0, 140},
  {2000, 60}, {0, 140}, {2000, 60}, {0, 140}, {2000, 300}, {0, 0}
};
// Кукушка: «ку-ку» дважды (фа — ре, малая терция)
static const MelodyNote buzzer_cuckoo[] = {
  {2794, 110}, {0, 50}, {2349, 180}, {0, 250},
  {2794, 110}, {0, 50}, {2349, 180}, {0, 0}
};
// Вестминстерский перезвон (первая фраза: соль# — фа# — ми — си)
static const MelodyNote buzzer_westminster[] = {
  {3322, 200}, {0, 30}, {2960, 200}, {0, 30}, {2637, 200}, {0, 30}, {1976, 400}, {0, 0}
};
// Динь-дон, как дверной звонок (ми — до)
static const MelodyNote buzzer_dingdong[] = {
  {2637, 220}, {0, 30}, {2093, 380}, {0, 0}
};
// Трель: быстрое чередование двух нот, как птичка
static const MelodyNote buzzer_trill[] = {
  {3000, 25}, {3550, 25}, {3000, 25}, {3550, 25}, {3000, 25}, {3550, 25},
  {3000, 25}, {3550, 25}, {3000, 25}, {3550, 25}, {0, 0}
};
// Мажорный аккорд вверх: до — ми — соль — до
static const MelodyNote buzzer_chord[] = {
  {2093, 70}, {2637, 70}, {3136, 70}, {4186, 160}, {0, 0}
};
// Капля: быстрое скольжение вверх
static const MelodyNote buzzer_drop[] = {
  {1500, 12}, {1700, 12}, {1900, 12}, {2150, 12}, {2400, 12}, {2700, 12},
  {3000, 12}, {3350, 12}, {3700, 12}, {4100, 30}, {0, 0}
};
// Электронные часы: двойной писк 4 кГц, как ежечасный сигнал наручных часов
static const MelodyNote buzzer_watch[] = {
  {4000, 45}, {0, 70}, {4000, 45}, {0, 0}
};
static const MelodyNote* const buzzer_melodies[BUZZER_MELODY_COUNT] = {
  buzzer_double,
  buzzer_triple,
  buzzer_up,
  buzzer_down,
  buzzer_siren,
  buzzer_short,
  buzzer_pips,
  buzzer_cuckoo,
  buzzer_westminster,
  buzzer_dingdong,
  buzzer_trill,
  buzzer_chord,
  buzzer_drop,
  buzzer_watch
};

uint16_t buzzerScaledDuration(uint16_t dur) {
  uint16_t total = mydata.buzzer_duration;
  if (total < 50) total = 50;
  uint32_t scaled = ((uint32_t)dur * total) / 150UL;
  if (scaled < 10) scaled = 10;
  if (scaled > 2000) scaled = 2000;
  return (uint16_t)scaled;
}

void ws2812_effect() {
  bool ws2812_enable = mydata.ws2812_enable;
  bool ap_mode = mydata.ap_mode;
  uint8_t ws2812_anim = mydata.ws2812_anim;
  uint8_t anim_by_mode = mydata.anim_by_mode;
  uint8_t anim_time_mode = mydata.anim_time_mode;
  uint8_t anim_data_mode = mydata.anim_data_mode;
  uint8_t autoshow_min = mydata.autoshow_min;
  uint8_t autoshow_select_sec[7];
  memcpy(autoshow_select_sec, mydata.autoshow_select_sec, sizeof(mydata.autoshow_select_sec));
  int display = ::display;
  int displayState = ::displayState;

  if (!ws2812_enable && !ap_mode) {
    ws2812_set_brightness(0);
    fill_solid(leds, LEDS_COUNT, CRGB::Black);
  ws2812_show(leds, LEDS_COUNT, LEDS_PIN);
  if (ap_mode) hue = 0;
    return;
  }

  // яркость по уровням освещённости (или ручная) считает AutoBrightness() в loop2, с плавным переходом
  int lb = led_bright;
  ws2812_set_brightness(lb < 0 ? pctToBright(mydata.led_manual) : (byte)lb);

  byte anim = ws2812_anim;
  if (anim_by_mode) {
    if (displayState == MODE_TIME) anim = anim_time_mode;
    else anim = anim_data_mode;
  }
  if (anim == 0) {
    byte interval = max((byte)1, mydata.ws2812_random_sec);   // «интервал случайной смены», с
    static byte prev_display = 0;
    uint32_t ticks = ws2812_hw_ticks;
    if (display != prev_display) {
      ws2812_last_random_tick = ticks;
      byte next;
      do { next = random(1, 20); } while (next == ws2812_rand_anim);
      ws2812_rand_anim = next;
      prev_display = display;
    }
    if (ticks - ws2812_last_random_tick >= (uint32_t)interval * 33UL) {
      ws2812_last_random_tick = ticks;
      byte next;
      do { next = random(1, 20); } while (next == ws2812_rand_anim);
      ws2812_rand_anim = next;
    }
    anim = ws2812_rand_anim;
  }

  if (ap_mode) {
    hue = 0;
    anim = 15;
  }

  if (idex < 0 || idex >= LEDS_COUNT) idex = 0;

  switch (anim) {
    case 1: // Rainbow fade
      fill_rainbow(leds, LEDS_COUNT, hue, 7);
      hue++;
      break;

    case 2: // Running rainbow
      leds[idex] = CRGB(CHSV(hue, 255, 255));
      fadeToBlackBy(leds, LEDS_COUNT, 20);
      idex = (idex + 1) % LEDS_COUNT;
      hue += 4;
      break;

    case 3: // Random colors
      if (phase % 30 == 0)
        for (int i = 0; i < LEDS_COUNT; i++)
          leds[i] = CHSV(random(256), 255, 255);
      phase++;
      break;

    case 4: // Color bounce
      fadeToBlackBy(leds, LEDS_COUNT, 40);
      leds[idex] = CRGB(CHSV(hue, 255, 255));
      if (bouncedirection == 0) { idex++; if (idex >= LEDS_COUNT) { bouncedirection = 1; idex--; } }
      else { idex--; if (idex < 0) { bouncedirection = 0; idex++; } }
      hue += 2;
      break;

    case 5: { // Color bounce fade
      fadeToBlackBy(leds, LEDS_COUNT, 60);
      leds[idex] = CRGB(CHSV(hue, 255, 255));
      int iL1 = (idex + 1) % LEDS_COUNT;
      int iL2 = (idex + 2) % LEDS_COUNT;
      int iR1 = (idex - 1 + LEDS_COUNT) % LEDS_COUNT;
      int iR2 = (idex - 2 + LEDS_COUNT) % LEDS_COUNT;
      leds[iL1] = CRGB(CHSV(hue, 255, 150));
      leds[iR1] = CRGB(CHSV(hue, 255, 150));
      leds[iL2] = CRGB(CHSV(hue, 255, 60));
      leds[iR2] = CRGB(CHSV(hue, 255, 60));
      if (bouncedirection == 0) { idex++; if (idex >= LEDS_COUNT) { bouncedirection = 1; idex--; } }
      else { idex--; if (idex < 0) { bouncedirection = 0; idex++; } }
      hue += 2;
      break;
    }

    case 6: { // Fire
      for (int i = LEDS_COUNT - 1; i > 0; i--)
        fire_heat[i] = (fire_heat[i - 1] + fire_heat[i]) / 2;
      fire_heat[0] = random8(255);
      for (int i = 0; i < LEDS_COUNT; i++)
        leds[i] = HeatColor(fire_heat[i]);
      break;
    }

    case 7: // Twinkle
      for (int i = 0; i < LEDS_COUNT; i++) {
        if (random8() < 20) leds[i] = CHSV(random(256), 255, 255);
        else leds[i].nscale8(230);
      }
      break;

    case 8: // Strobe
      fill_solid(leds, LEDS_COUNT, (phase % 8 == 0) ? CRGB(CHSV(hue, 255, 255)) : CRGB::Black);
      hue += 8;
      phase++;
      break;


    case 9: // Sparkle
      for (int i = 0; i < LEDS_COUNT; i++) {
        if (random8() < 5) leds[i] = CRGB::White;
        else leds[i].nscale8(220);
      }
      break;

    case 10: // Static warm white
      fill_solid(leds, LEDS_COUNT, CRGB(255, 160, 60));
      break;

    case 11: // Theater chase
      for (int i = 0; i < LEDS_COUNT; i++)
        leds[i] = ((i + phase / 4) % 3 == 0) ? CRGB(CHSV(hue, 255, 255)) : CRGB::Black;
      phase++;
      hue++;
      break;

    case 12: // Theater chase rainbow
      for (int i = 0; i < LEDS_COUNT; i++)
        leds[i] = ((i + phase / 4) % 3 == 0) ? CRGB(CHSV(hue + i * 30, 255, 255)) : CRGB::Black;
      phase++;
      hue++;
      break;

    case 13: // Running lights
      for (int i = 0; i < LEDS_COUNT; i++) {
        int p = (i + phase / 2) * 64 / LEDS_COUNT;
        leds[i] = CHSV(hue, 255, sin8(p));
      }
      hue++;
      phase++;
      break;

    case 14: // Color wipe
      leds[(phase / 4) % LEDS_COUNT] = CRGB(CHSV(hue, 255, 255));
      if (phase % 4 == 0)
        if ((phase / 4) % LEDS_COUNT == 0) hue += 8;
      phase++;
      break;

    case 15: { // Pulse one color
  static uint8_t hp = 0;
  uint8_t b;
  if (hp < 8) b = sin8(hp * 32);
  else if (hp < 12) b = 0;
  else if (hp < 22) b = sin8((hp - 12) * 18);
  else if (hp < 40) b = 0;
  else b = 0, hp = 0;
  hp++;
  uint8_t cp = LEDS_COUNT / 2;
  for (int i = 0; i < LEDS_COUNT; i++) {
    uint8_t dist = abs(i - cp);
    uint8_t br = (b > dist * 40) ? b - dist * 40 : 0;
    leds[i] = CHSV(hue, 255, br);
  }
  if (hp % 8 == 0) hue++;
break;
    }

    case 16: { // Bouncing balls
      if (!ball_init) { ball_init = 1; for (int i = 0; i < 3; i++) { ball_pos[i] = i * 85; ball_speed[i] = 4 + i * 2; } }
      for (int i = 0; i < 3; i++) {
        ball_pos[i] += ball_speed[i];
        if (ball_pos[i] >= (LEDS_COUNT - 1) * 255) { ball_speed[i] = -ball_speed[i]; ball_pos[i] = (LEDS_COUNT - 1) * 255; }
        if (ball_pos[i] < 0) { ball_speed[i] = -ball_speed[i]; ball_pos[i] = 0; }
      }
      fadeToBlackBy(leds, LEDS_COUNT, 40);
      for (int i = 0; i < 3; i++) {
        byte idx = ball_pos[i] / 255;
        byte bright = ball_pos[i] % 255;
        leds[idx] += CHSV(i * 85, 255, bright);
      }
      break;
    }

    case 17: { // Pacman
      byte pos = (phase / 4) % (LEDS_COUNT + 3);
      byte on = (phase / 4) % (LEDS_COUNT * 2) < LEDS_COUNT;
      fadeToBlackBy(leds, LEDS_COUNT, 20);
      for (int i = 0; i < LEDS_COUNT; i++)
        if (i == pos && on) leds[i] = CRGB(CHSV(32, 255, 255));
      phase++;
      break;
    }

    case 18: // Matrix rain
      for (int i = 0; i < LEDS_COUNT; i++) {
        if (random8() < 10) leds[i] = CRGB::Green;
        else if (random8() < 30) leds[i] = CRGB(0, 50, 0);
        else leds[i].nscale8(200);
      }
      break;

case 19: // Snow sparkle - falling snow
{
  static uint8_t snow_mask = 0;
  static uint8_t snow_step = 0;
  snow_step++;
  if (snow_step >= 5) {
    snow_step = 0;
    snow_mask = (snow_mask << 1) & 0x3F;
    if (random(100) < 25) snow_mask |= 1;
  }
  fill_solid(leds, LEDS_COUNT, CHSV(160, 50, 80));
  for (int i = 0; i < LEDS_COUNT; i++)
    if (snow_mask & (1 << i)) leds[i] = CRGB::White;
  break;
}
  default: break;
  }
  ws2812_show(leds, LEDS_COUNT, LEDS_PIN);
}
void ws2812Task(void* pvParameters) {
  while (1) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (offtime_active) {
      ws2812_set_brightness(0);
      fill_solid(leds, LEDS_COUNT, CRGB::Black);
      ws2812_show(leds, LEDS_COUNT, LEDS_PIN);
    } else {
      ws2812_effect();
    }
  }
}

void vemlTask(void* pvParameters) {
  static byte veml_retry_count = 0;
  static byte veml_bad_count = 0;
  while (1) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if ((!mydata.veml_enable && !mydata.bright_auto) || offtime_active) continue;   // датчик нужен подсветке или индикаторам
    if (!veml_ok) {
      veml_retry_count++;
      if (veml_retry_count >= 60) {   // ~60 с при опросе раз в секунду
        veml_retry_count = 0;
        vemlRecover(true);
      }
      continue;
    }
    Wire.beginTransmission(VEML7700_I2CADDR_DEFAULT);
    byte i2c_err = Wire.endTransmission();
    if (i2c_err != 0) {
      veml_ok = false;
      veml_bad_count = 0;
      log_add('W', "VEML7700 I2C err=%d", i2c_err);
      vemlRecover(true);
      continue;
    }
    float lux = veml.readLux(VEML_LUX_NORMAL_NOWAIT);
    if (!isfinite(lux) || lux < 0 || lux > 150000) {
      veml_bad_count++;
      if (veml_bad_count >= 3) {
        veml_ok = false;
        veml_bad_count = 0;
        log_add('W', "VEML7700 bad lux");
        vemlRecover(true);
      }
      continue;
    }
    veml_bad_count = 0;
    if (lux > 65535) lux = 65535;
    vemllux = (uint16_t)lux;
    // яркость индикаторов выставляет AutoBrightness() в loop2 (уровни, гистерезис, плавный переход)
  }
}

// NTP: до первой удачной синхронизации — попытка каждые 3 с, дальше по интервалу из настроек.
// Выполняется здесь, а не в loop1, чтобы ожидание ответа сервера не останавливало индикацию.
void ntpService() {
  static uint32_t lastTry = 0;
  if (WiFi.status() != WL_CONNECTED) return;
  uint32_t now = millis();
  if (!time_synced || ntp_request) {
    if (lastTry != 0 && now - lastTry < 3000UL && !ntp_request) return;
    lastTry = now;
    ntp_request = false;
    if (NTPClientUpdate(true) && mydata.ntp_sync_enable) {
      NtpSyncTimer.setInterval(mydata.ntp_sync_interval * 60000UL);
      NtpSyncTimer.start();
    }
    return;
  }
  if (mydata.ntp_sync_enable && NtpSyncTimer.isReady()) {
    log_add('I', "NTP sync");
    NTPClientUpdate(true);
    NtpSyncTimer.setInterval(mydata.ntp_sync_interval * 60000UL);
    NtpSyncTimer.start();
  }
}

void networkTask(void* pvParameters) {
  while (1) {
    ntpService();
    if (alarm_state != ALARM_PLAYING && buzzer_state != ACTIVE) {
      static bool firstOnline = true;   // первый запрос погоды и курсов — сразу после подключения
      bool online = WiFi.status() == WL_CONNECTED;
      if (online && (owm_request || firstOnline || OwmUpdateTimer.isReady()) && strlen(mydata.owMapApiKey) > 0 && strlen(mydata.owCity) > 0) {
        log_add('I', "OWM update");
        getTemp2(0);
      }
      owm_request = false;

      if (strlen(mydata.NarodmoonApi) > 0 && strlen(mydata.NarodmoonID) > 0) {
        bool force = narod_request;
        narod_request = false;
        narodmonUpdate(force);
      }

      if (online && (firstOnline || CoinUpdateTimer.isReady())) {
        updateCryptoRates();
      }
      if (online) firstOnline = false;

    }
    vTaskDelay((time_synced ? 1000 : 250) / portTICK_PERIOD_MS);
  }
}

// Громкость пьезозуммера. Громкость звука задаёт амплитуда основной гармоники ШИМ, она равна sin(π·D)
// (D — скважность, максимум при 50 %), а слух воспринимает громкость логарифмически. Поэтому раньше
// (громкость → скважность напрямую) почти вся регулировка была внизу шкалы: от 30 % до 100 % звук почти
// не менялся. Теперь % громкости переводится в децибелы — 100 % = максимум, 1 % = −30 дБ, каждые 10 %
// примерно +3 дБ, — а амплитуда в скважность: D = asin(A) / π. ШИМ 12 бит, чтобы тихие уровни не были ступеньками.
#define BUZZER_RES_BITS 12
#define BUZZER_RANGE_DB 30.0f

// Скважность (из 4096) для громкости 0..100 % — посчитана заранее по формуле выше: без powf/asinf
// в прошивке меньше на ~5 КБ
static const uint16_t BUZZER_DUTY_TABLE[101] = {
  0, 41, 43, 44, 46, 47, 49, 51, 53, 55, 56, 58, 61, 63, 65, 67, 70,
  72, 75, 77, 80, 83, 86, 89, 92, 95, 99, 102, 106, 110, 114, 118, 122, 126,
  131, 135, 140, 145, 150, 156, 161, 167, 173, 179, 185, 192, 199, 206, 213, 221, 229,
  237, 246, 255, 264, 273, 283, 293, 304, 315, 326, 338, 351, 363, 377, 390, 405, 419,
  435, 451, 468, 485, 503, 522, 542, 562, 584, 606, 629, 654, 679, 706, 734, 763, 794,
  827, 861, 898, 936, 977, 1021, 1068, 1119, 1173, 1234, 1300, 1375, 1462, 1567, 1706, 2048
};

uint16_t buzzerDuty(byte vol) {
  return BUZZER_DUTY_TABLE[vol > 100 ? 100 : vol];
}

// Нота freq Гц с громкостью vol % (0 Гц или 0 % — тишина). Как ledcWriteTone(), но со своей скважностью
void buzzerTone(uint16_t freq, byte vol) {
  if (freq == 0 || vol == 0) {
    ledcWrite(BUZZER_CHANNEL, 0);
    return;
  }
  ledcSetup(BUZZER_CHANNEL, freq, BUZZER_RES_BITS);
  ledcWrite(BUZZER_CHANNEL, buzzerDuty(vol));
}

// День недели по дате: 0 — Пн … 6 — Вс (алгоритм Сакамото, годы 2000–2099)
byte weekdayMon0() {
  static const byte t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  int y = 2000 + year, m = month + 1, d = dayOfMonth;
  if (m < 3) y--;
  int w = (y + y / 4 - y / 100 + y / 400 + t[(m - 1) % 12] + d) % 7;   // 0 — воскресенье
  return (w + 6) % 7;
}

// Какой будильник должен сработать сейчас (-1 — никакой)
int alarmDue() {
  byte bit = 1 << weekdayMon0();
  for (byte i = 0; i < mydata.alarm_count && i < ALARM_MAX; i++) {
    const AlarmCfg& a = mydata.alarms[i];
    if (a.enable && a.hour == hour && a.minute == minute && (a.days & bit)) return i;
  }
  return -1;
}

// Запуск мелодии будильника i: по его времени или кнопкой «Старт» (test — проверка)
void alarmStart(byte i, bool test) {
  const AlarmCfg& a = mydata.alarms[i];
  alarm_active = i;
  alarm_play_melody = a.melody < MELODY_COUNT ? a.melody : 0;
  alarm_play_volume = min<byte>(a.volume, 100);
  alarm_play_duration = a.duration ? a.duration : 30;
  alarm_trig_h = test ? 255 : hour;
  alarm_trig_m = test ? 255 : minute;
  alarm_note_idx = 0;
  alarm_state = ALARM_PLAYING;
  alarm_start_ms = millis();
  alarm_note_start_ms = millis();
  buzzer_state = IDLE;
  ledcWrite(BUZZER_CHANNEL, 0);
  MelodyNote n = melodies[alarm_play_melody][0];
  if (n.freq > 0) {
    buzzerTone(n.freq, alarm_play_volume);
  }
  alarmTimer.setInterval(n.dur);
  alarmTimer.reset();
}

// Первая нота сигнала зуммера: по интервалу и кнопкой «Старт» (проверка)
void buzzerStartMelody() {
  buzzer_note_idx = 0;
  byte idx = mydata.buzzer_melody_idx;
  if (idx >= BUZZER_MELODY_COUNT) idx = 0;
  MelodyNote n = buzzer_melodies[idx][0];
  buzzerTone(n.freq, mydata.buzzer_volume);
  buzzer_state = ACTIVE;
  buzzerTimer.setInterval(buzzerScaledDuration(n.dur));
  buzzerTimer.reset();
}

void alarmStop() {
  ledcWriteTone(BUZZER_CHANNEL, 0);
  ledcWrite(BUZZER_CHANNEL, 0);
  alarm_state = ALARM_DONE;
}

void loop2 (void* pvParameters) {
  while (1) {
    loop2_heartbeat_ms = millis();
    if (offtime_active) {
      ledcWrite(PWM_CHANNEL, nixiePwmValue(0));
    }
    static uint32_t brightTick = 0;
    if (millis() - brightTick >= 100) {
      brightTick = millis();
      AutoBrightness();
    }

  byte test_cmd = alarm_test_cmd;
  if (test_cmd) {
    alarm_test_cmd = 0;
    if (test_cmd == 0xFF) {
      if (alarm_state == ALARM_PLAYING) {
        log_add('I', "Alarm melody stopped");
        alarmStop();
      }
    } else if (test_cmd <= mydata.alarm_count && test_cmd <= ALARM_MAX) {
      log_add('I', "Alarm %d melody test start", test_cmd);
      alarmStart(test_cmd - 1, true);
    }
  }

  int due = (alarm_state == ALARM_IDLE && time_synced && second < 3) ? alarmDue() : -1;
  if (alarm_state == ALARM_PLAYING) {
    if (alarmTimer.isReady()) {
      alarm_note_idx++;
      byte idx = alarm_play_melody;
      MelodyNote n = melodies[idx][alarm_note_idx];
      if (n.freq == 0 && n.dur == 0) {
        if (alarm_play_duration > 0
            && millis() - alarm_start_ms < (unsigned long)alarm_play_duration * 1000UL) {
          alarm_note_idx = 0;
          n = melodies[idx][0];
          if (n.freq > 0) {
            buzzerTone(n.freq, alarm_play_volume);
          } else {
            ledcWrite(BUZZER_CHANNEL, 0);
          }
          alarm_note_start_ms = millis();
          alarmTimer.setInterval(n.dur);
          alarmTimer.reset();
        } else {
          ledcWriteTone(BUZZER_CHANNEL, 0);
          ledcWrite(BUZZER_CHANNEL, 0);
          alarm_state = ALARM_DONE;
        }
      } else if (n.freq > 0) {
        buzzerTone(n.freq, alarm_play_volume);
        alarm_note_start_ms = millis();
        alarmTimer.setInterval(n.dur);
        alarmTimer.reset();
      } else {
        ledcWrite(BUZZER_CHANNEL, 0);
        alarm_note_start_ms = millis();
        alarmTimer.setInterval(n.dur);
        alarmTimer.reset();
      }
    }
    if (millis() - alarm_note_start_ms > 5000UL) {
      ledcWriteTone(BUZZER_CHANNEL, 0);
      ledcWrite(BUZZER_CHANNEL, 0);
      alarm_state = ALARM_DONE;
    }
    if (alarm_play_duration > 0
        && millis() - alarm_start_ms >= (unsigned long)alarm_play_duration * 1000UL) {
      ledcWriteTone(BUZZER_CHANNEL, 0);
      ledcWrite(BUZZER_CHANNEL, 0);
      alarm_state = ALARM_DONE;
    }
  } else if (due >= 0) {
    log_add('I', "Alarm %d", due + 1);
    alarmStart(due, false);
  } else if (alarm_state == ALARM_DONE
      && (hour != alarm_trig_h || minute != alarm_trig_m || second > 10)) {
    alarm_state = ALARM_IDLE;
  }

  byte btest = buzzer_test_cmd;
  if (btest) {
    buzzer_test_cmd = 0;
    if (btest == 1 && alarm_state != ALARM_PLAYING) {
      log_add('I', "Buzzer signal test start");
      buzzer_testing = true;
      buzzer_test_start = millis();
      buzzerStartMelody();
    } else if (btest == 2 && buzzer_testing) {
      log_add('I', "Buzzer signal test stop");
      buzzer_testing = false;
      ledcWriteTone(BUZZER_CHANNEL, 0);
      ledcWrite(BUZZER_CHANNEL, 0);
      buzzer_state = IDLE;
    }
  }
  if (alarm_state == ALARM_PLAYING) buzzer_testing = false;   // будильник важнее проверки

  if (alarm_state != ALARM_PLAYING) {
    if (!mydata.buzzer_enable && !buzzer_testing && buzzer_state != IDLE) {
      ledcWriteTone(BUZZER_CHANNEL, 0);
      ledcWrite(BUZZER_CHANNEL, 0);
      buzzer_state = IDLE;
    }
    byte buzzer_interval = mydata.buzzer_interval;
    if (buzzer_interval != 5 && buzzer_interval != 10 && buzzer_interval != 30 && buzzer_interval != 60) buzzer_interval = 5;
    if (mydata.buzzer_enable && time_synced && !offtime_active && buzzer_state == IDLE && minute % buzzer_interval == 0 && second < 3
        && (hour != buzzer_last_hour || minute != buzzer_last_minute)) {
      buzzer_last_hour = hour;
      buzzer_last_minute = minute;
      buzzerStartMelody();
    }
    if (buzzer_state == ACTIVE && buzzerTimer.isReady()) {
      buzzer_note_idx++;
      byte idx = mydata.buzzer_melody_idx;
      if (idx >= BUZZER_MELODY_COUNT) idx = 0;
      const MelodyNote* melody = buzzer_melodies[idx];
      MelodyNote n = melody[buzzer_note_idx];
      if (n.freq == 0 && n.dur == 0) {
        ledcWriteTone(BUZZER_CHANNEL, 0);
        ledcWrite(BUZZER_CHANNEL, 0);
        if (buzzer_testing && millis() - buzzer_test_start < 30000UL) {
          // проверка: повтор сигнала через 1 с, пока не нажата «Стоп» (не дольше 30 с)
          buzzer_note_idx = 255;   // ++ даст 0 — сигнал сначала
          buzzerTimer.setInterval(1000);
          buzzerTimer.reset();
        } else {
          buzzer_state = buzzer_testing ? IDLE : COOLDOWN;
          buzzer_testing = false;
        }
      } else {
        if (n.freq > 0) {
          buzzerTone(n.freq, mydata.buzzer_volume);
        } else {
          ledcWriteTone(BUZZER_CHANNEL, 0);
          ledcWrite(BUZZER_CHANNEL, 0);
        }
        buzzerTimer.setInterval(buzzerScaledDuration(n.dur));
        buzzerTimer.reset();
      }
    }
    if (buzzer_state == COOLDOWN && second > 0) {
      buzzer_state = IDLE;
    }
  }

    vTaskDelay(2);
  }
}




