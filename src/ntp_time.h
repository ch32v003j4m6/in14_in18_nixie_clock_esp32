// Время: синхронизация по NTP, ход часов и смена даты
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

// Синхронизация времени по NTP. Время меняется только при удачном ответе сервера:
// при неудаче NTPClient возвращает время от millis() (например 07:00 при GMT+7), его брать нельзя.
// force — запросить сервер сразу, иначе NTPClient сам решает по своему интервалу.
bool TimeUpdate(bool force = false)
{
  if (ntpMutex) xSemaphoreTake(ntpMutex, portMAX_DELAY);
  if (!ntp_begun) {
    timeClient.begin();
    ntp_begun = true;
  }
  bool ok = (force || !time_synced) ? timeClient.forceUpdate() : timeClient.update();
  unsigned long epoch = timeClient.getEpochTime();           // уже со смещением часового пояса
  long offset = 3600L * mydata.GMT;
  bool valid = ok && (long)(epoch - offset) >= 1700000000L;  // не раньше ноября 2023
  if (valid) {
    time_t t = (time_t)epoch;
    struct tm* tmv = gmtime(&t);
    if (tmv) {
      // новое время забирает loop1 (см. loop1.h); накопленные тики секундного таймера сбрасываются,
      // а сам таймер начинает отсчёт заново — иначе после загрузки часы спешат на время подключения к WiFi
      portENTER_CRITICAL(&secondTimerMux);
      pend_h = tmv->tm_hour;
      pend_m = tmv->tm_min;
      pend_s = tmv->tm_sec;
      pend_day = tmv->tm_mday;
      pend_month = tmv->tm_mon;
      pend_year = tmv->tm_year % 100;
      time_pending = true;
      second_ticks = 0;
      portEXIT_CRITICAL(&secondTimerMux);
      if (Timer1_Cfg) timerWrite(Timer1_Cfg, 0);
      time_synced = true;
    } else {
      valid = false;
    }
  }
  if (ntpMutex) xSemaphoreGive(ntpMutex);
  if (valid) log_add('I', "NTP time %02d:%02d:%02d %02d.%02d.%02d GMT%+d server=%s", pend_h, pend_m, pend_s, pend_day, pend_month + 1, pend_year, mydata.GMT, mydata.NTPserver);
  else log_add('W', "NTP update failed (server=%s)", mydata.NTPserver);
  return valid;
}

bool NTPClientUpdate(bool force = false)
{
  if (ntpMutex) xSemaphoreTake(ntpMutex, portMAX_DELAY);
  timeClient.setPoolServerName(mydata.NTPserver);
  timeClient.setTimeOffset(3600 * mydata.GMT);
  if (ntpMutex) xSemaphoreGive(ntpMutex);
  return TimeUpdate(force);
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
