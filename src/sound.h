// Звук: громкость зуммера, будильники, сигнал каждые N минут
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

static byte buzzer_note_idx = 0;
static byte buzzer_last_hour = 255;
static byte buzzer_last_minute = 255;

uint16_t buzzerScaledDuration(uint16_t dur) {
  uint16_t total = mydata.buzzer_duration;
  if (total < 50) total = 50;
  uint32_t scaled = ((uint32_t)dur * total) / 150UL;
  if (scaled < 10) scaled = 10;
  if (scaled > 2000) scaled = 2000;
  return (uint16_t)scaled;
}

// Громкость: % -> скважность по таблице buzzerDuty() (clock_logic.h, шкала в децибелах)
// Нота freq Гц с громкостью vol % (0 Гц или 0 % — тишина). Как ledcWriteTone(), но со своей скважностью
void buzzerTone(uint16_t freq, byte vol) {
  if (freq == 0 || vol == 0) {
    ledcWrite(BUZZER_CHANNEL, 0);
    return;
  }
  ledcSetup(BUZZER_CHANNEL, freq, BUZZER_RES_BITS);
  ledcWrite(BUZZER_CHANNEL, buzzerDuty(vol));
}

// День недели сегодня: 0 — Пн … 6 — Вс (clock_logic.h)
byte weekdayMon0() {
  return weekdayMon0(dayOfMonth, month, year);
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
