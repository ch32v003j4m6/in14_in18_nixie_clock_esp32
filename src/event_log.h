// Журнал событий (вкладка «Лог») и вывод в Serial
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

// Журнал для вкладки «Лог»: последние LOG_ENTRIES записей. Отладочные записи анимаций и режимов
// (A, S, D, T) идут только в Serial, пока на вкладке не включено «Подробно» — иначе вытеснят остальные
#define LOG_ENTRIES 50
#define LOG_LINE_LEN 128
struct LogEntry {
  uint32_t time;
  char level;
  char msg[LOG_LINE_LEN];
};
LogEntry log_entries[LOG_ENTRIES];
byte log_write_idx = 0;
byte log_count = 0;
volatile uint32_t log_seq = 0;      // растёт с каждой записью и очисткой (вкладка обновляется только при изменении)
volatile bool log_verbose = false;  // сохранять и отладочные записи
portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;   // log_add вызывают задачи на обоих ядрах

bool logIsDebug(char level) {
  return level == 'A' || level == 'S' || level == 'D' || level == 'T';
}

void log_add(char level, const char* fmt, ...) {
  char buf[LOG_LINE_LEN];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, LOG_LINE_LEN, fmt, args);
  va_end(args);
  uint32_t now = millis();
  Serial.printf("[%lu] %c: %s\n", now, level, buf);
  if (logIsDebug(level) && !log_verbose) return;
  portENTER_CRITICAL(&logMux);
  LogEntry& e = log_entries[log_write_idx];
  e.time = now;
  e.level = level;
  memcpy(e.msg, buf, LOG_LINE_LEN);
  e.msg[LOG_LINE_LEN - 1] = 0;
  log_write_idx = (log_write_idx + 1) % LOG_ENTRIES;
  if (log_count < LOG_ENTRIES) log_count++;
  log_seq++;
  portEXIT_CRITICAL(&logMux);
}

void log_clear() {
  portENTER_CRITICAL(&logMux);
  log_write_idx = 0;
  log_count = 0;
  log_seq++;
  portEXIT_CRITICAL(&logMux);
}
