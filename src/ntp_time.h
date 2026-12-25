// Время: синхронизация системных часов по SNTP (встроенный клиент ESP-IDF), часовой пояс, ход часов
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.
//
// SNTP сам опрашивает сервер в фоне (интервал — из настроек) и выставляет системные часы, часовой пояс
// применяет библиотека (TZ). loop1 каждую секунду берёт из системных часов
// местное время (см. loop1.h); до первой синхронизации часы идут от секундного таймера (calculateTime).

static char sntp_server[40];            // sntp_setservername хранит указатель: своя копия адреса
static volatile bool sntp_got = false;  // пришёл ответ сервера (колбэк из задачи tcpip)

static void sntpSyncCb(struct timeval* tv) { sntp_got = true; }

// Строка TZ текущего пояса
void tzString(char* out, int n) { tzPosix(mydata.tz_idx, out, n); }

// (Пере)запуск SNTP с текущими настройками: сервер, часовой пояс, интервал. Первый запрос — сразу.
// Вызывается только из networkTask.
void sntpApply(bool quiet = false)
{
  char tz[48];
  tzString(tz, sizeof(tz));
  setenv("TZ", tz, 1);
  tzset();
  if (sntp_enabled()) sntp_stop();
  strlcpy(sntp_server, mydata.NTPserver[0] ? mydata.NTPserver : "pool.ntp.org", sizeof(sntp_server));
  sntp_setoperatingmode(SNTP_OPMODE_POLL);
  sntp_setservername(0, sntp_server);
  // без периодической синхронизации — раз в сутки (часы без неё за сутки уходят на секунды)
  sntp_set_sync_interval((uint32_t)(mydata.ntp_sync_enable ? mydata.ntp_sync_interval : 1440) * 60000UL);
  sntp_set_time_sync_notification_cb(sntpSyncCb);
  sntp_init();
  if (!quiet) log_add('I', "SNTP start server=%s tz=%s interval=%d min", sntp_server, tz, mydata.ntp_sync_enable ? mydata.ntp_sync_interval : 1440);
}

// Время через программную перезагрузку (прошивка, перезагрузка по расписанию или с сервера, сбой):
// системные часы ESP32 её не переживают, а память RTC — да. loop1 постоянно записывает туда текущее
// время (timeKeepSave), при загрузке оно восстанавливается с поправкой на время перезагрузки — часы
// показывают время сразу, не дожидаясь сети, SNTP потом уточнит его. После включения питания память
// RTC случайная (проверка — сигнатура и контрольное слово), время неизвестно до первой синхронизации.
RTC_NOINIT_ATTR static uint32_t tkMagic;
RTC_NOINIT_ATTR static uint64_t tkUs;      // время, мкс от 1970
RTC_NOINIT_ATTR static uint32_t tkCheck;
#define TK_MAGIC 0x544B4550UL
#define TK_BOOT_US 400000ULL               // загрузчик до запуска программы (millis() его не считает)

static uint32_t tkSum(uint64_t us) { return (uint32_t)us ^ (uint32_t)(us >> 32) ^ 0x5AA5C33CUL; }

void timeKeepSave()
{
  if (!time_synced) return;
  struct timeval tv;
  gettimeofday(&tv, NULL);
  uint64_t us = (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec;
  tkMagic = 0;   // запись не атомарна: сброс посреди неё — сигнатура не совпадёт
  tkUs = us;
  tkCheck = tkSum(us);
  tkMagic = TK_MAGIC;
}

void timeKeepForget() { tkMagic = 0; }

void timeKeepAfterRestart()
{
  esp_reset_reason_t r = esp_reset_reason();
  bool soft = r == ESP_RST_SW || r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
  bool ok = soft && tkMagic == TK_MAGIC && tkCheck == tkSum(tkUs) && tkUs >= 1700000000ULL * 1000000ULL;
  tkMagic = 0;
  if (!ok) return;
  uint64_t us = tkUs + TK_BOOT_US + (uint64_t)millis() * 1000ULL;
  struct timeval tv = {(time_t)(us / 1000000ULL), (suseconds_t)(us % 1000000ULL)};
  settimeofday(&tv, NULL);
  char tz[48];
  tzString(tz, sizeof(tz));
  setenv("TZ", tz, 1);
  tzset();
  time_t now = tv.tv_sec;
  struct tm t;
  localtime_r(&now, &t);
  time_synced = true;
  log_add('I', "Time kept after restart: %02d:%02d:%02d %02d.%02d.%02d", t.tm_hour, t.tm_min, t.tm_sec,
          t.tm_mday, t.tm_mon + 1, t.tm_year % 100);
}

// Смена даты в полночь (между синхронизациями NTP дату больше никто не обновляет)
void advanceDate()
{
  if (dayOfMonth < 1) return;   // дата ещё не получена
  dateAdvance(dayOfMonth, month, year);
}

void calculateTime()
{
  second++;
  if (second > 59) {
    second = 0;
    minute++;
  }
  if (minute > 59) {
    minute = 0;
    hour++;
  }
  if (hour > 23) {
    hour = 0;
    advanceDate();
  }
}
