// Тренировка катодов газоразрядных ламп (IN-14, IN-18). Цифры, которые редко горят, со временем
// покрываются распылённым материалом соседних катодов и горят пятнами («отравление катодов»).
// Раз в сутки в заданное время лампы на несколько минут на полной яркости перебирают все цифры,
// точки и символьные лампы; ночное отключение на это время не действует. Можно запустить из веб-интерфейса.
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

#ifdef CATHODE_CLEAN
#define CLEAN_STEP_MS 1000UL   // каждая цифра горит 1 с, на соседних лампах — разные цифры

static uint32_t clean_start_ms = 0;
static uint32_t clean_len_ms = 0;

void cathodeCleanStart(bool manual)
{
  SwitchDisplayTimer.stop();   // автопоказ на время тренировки остановлен
  displayState = MODE_TIME;
  display = 0;
  off_effects = 0;
  on_effects = 0;
  timeon = false;              // без бегущих точек и гашения секунд (display.h)
  clean_step = 0;
  clean_start_ms = millis();
  clean_len_ms = (uint32_t)mydata.clean_minutes * 60000UL;
  clean_active = true;
  log_add('I', "Cathode cleaning started (%s, %d min)", manual ? "manual" : "schedule", mydata.clean_minutes);
}

void cathodeCleanStop(const char* why)
{
  clean_active = false;
  displayState = MODE_TIME;    // дальше — обычное время
  display = 0;
  timeon = true;
  newhour = hour;
  newminute = minute;
  newsecond = second;
  SetNixieBufer();
  log_add('I', "Cathode cleaning %s", why);
}

// Вызывается из loop1: команды веб-интерфейса, запуск по расписанию, окончание
void cathodeCleanTick(uint32_t now)
{
  byte cmd = clean_cmd;
  if (cmd) {
    clean_cmd = 0;
    if (cmd == 1 && !clean_active) cathodeCleanStart(true);
    else if (cmd == 2 && clean_active) cathodeCleanStop("stopped");
  }
  // запуск один раз в заданную минуту (только по настоящему времени)
  static int lastKey = -1;
  int key = hour * 60 + minute;
  if (key != lastKey) {
    lastKey = key;
    if (mydata.clean_enable && time_synced && !clean_active &&
        hour == mydata.clean_hour && minute == mydata.clean_minute)
      cathodeCleanStart(false);
  }
  if (!clean_active) return;
  if (now - clean_start_ms >= clean_len_ms) {
    cathodeCleanStop("done");
    return;
  }
  clean_step = (now - clean_start_ms) / CLEAN_STEP_MS;
  for (byte i = 0; i < 6; i++) Nixie[i] = (clean_step + i) % 10;
  byte s = clean_step % 4;     // символьные лампы по очереди
  lamp_celsius_hv31 = (s == 0);
  lamp_percent_hv32 = (s == 1);
  lamp_dot_hv31 = (s == 2);
  lamp_plus_hv32 = (s == 3);
}
#endif
