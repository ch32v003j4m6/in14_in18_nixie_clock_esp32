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
