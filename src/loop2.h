// loop2 (ядро 0): будильник, зуммер, автояркость
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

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
