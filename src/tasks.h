// Задачи FreeRTOS: датчик освещённости и сеть (NTP, погода, narodmon, курсы)
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

void getTemp2(byte i);
void narodmonUpdate(bool force = false);
bool updateCryptoRates();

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

// Время: запуск SNTP при подключении к WiFi и после смены настроек (ntp_request), журнал синхронизаций.
// Запросы к серверу SNTP делает сам, в фоне.
void ntpService() {
  static bool started = false;
  static uint32_t startMs = 0;
  static bool warned = false;
  if (WiFi.status() == WL_CONNECTED && (!started || ntp_request)) {
    ntp_request = false;
    started = true;
    startMs = millis();
    warned = false;
    sntpApply();
  }
  if (sntp_got) {
    sntp_got = false;
    time_t now = time(nullptr);
    if (now >= 1700000000L) {   // не раньше ноября 2023
      time_synced = true;
      struct tm t;
      localtime_r(&now, &t);
      log_add('I', "NTP time %02d:%02d:%02d %02d.%02d.%02d server=%s", t.tm_hour, t.tm_min, t.tm_sec,
              t.tm_mday, t.tm_mon + 1, t.tm_year % 100, sntp_server);
    }
  }
  // нет ответа 30 с (например, интернет после загрузки появился не сразу): запустить SNTP заново —
  // сам он после неудачи повторяет запрос всё реже и может ждать минутами
  if (started && !time_synced && millis() - startMs > 30000UL && WiFi.status() == WL_CONNECTED) {
    if (!warned) log_add('W', "NTP: no answer for 30 s (server=%s), retrying", sntp_server);
    warned = true;
    startMs = millis();
    sntpApply(true);
  }
}

void cloudService(bool online);   // cloud.h

void networkTask(void* pvParameters) {
  while (1) {
    ntpService();
    if (alarm_state != ALARM_PLAYING && buzzer_state != ACTIVE) {
      static bool firstOnline = true;   // первый запрос погоды и курсов — сразу после подключения
      if (wifiNetBack) {   // сеть вернулась после перерыва (wifi_conn.h): данные устарели — обновить сразу
        wifiNetBack = false;
        firstOnline = true;
        narod_request = true;
      }
      // первые секунды после подключения сеть ещё не отвечает (запросы дают HTTP -1): начинать
      // после синхронизации времени (SNTP — признак, что сеть работает), но не позже чем через 20 с;
      // время может быть уже известно (перезагрузка, перерыв связи) — тогда хотя бы через 3 с
      static bool wasLinked = false;
      static uint32_t onlineSince = 0;
      bool linked = WiFi.status() == WL_CONNECTED;
      if (linked && !wasLinked) onlineSince = millis();
      wasLinked = linked;
      bool online = linked && millis() - onlineSince > 3000UL && (time_synced || millis() - onlineSince > 20000UL);
      if (online && (owm_request || firstOnline || OwmUpdateTimer.isReady()) && strlen(mydata.owMapApiKey) > 0 && strlen(mydata.owCity) > 0) {
        log_add('I', "OWM update");
        getTemp2(0);
      }
      if (online) owm_request = false;

      if (online && strlen(mydata.NarodmoonApi) > 0 && strlen(mydata.NarodmoonID) > 0) {
        bool force = narod_request;
        narod_request = false;
        narodmonUpdate(force);
      }

      static uint32_t ratesRetryAt = 0;   // после неудачи — повтор через минуту, а не через 10
      if (online && (firstOnline || CoinUpdateTimer.isReady() || (ratesRetryAt && (int32_t)(millis() - ratesRetryAt) >= 0))) {
        ratesRetryAt = 0;
        if (!updateCryptoRates()) ratesRetryAt = millis() + 60000UL;
      }
      if (online) firstOnline = false;
      cloudService(online);   // сервис управления (cloud.h)

    }
    vTaskDelay((time_synced ? 1000 : 250) / portTICK_PERIOD_MS);
  }
}
