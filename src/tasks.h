// Задачи FreeRTOS: датчик освещённости и сеть (NTP, погода, narodmon, курсы)
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

void getTemp2(byte i);
void narodmonUpdate(bool force = false);
void updateCryptoRates();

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
