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
      // новое время забирает loop1 (см. loop.h); накопленные тики секундного таймера сбрасываются,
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

// Если SSID в настройках потерян — берём последнюю сеть, которую ESP32 сам хранит в NVS
// (WiFi.begin(ssid, pass) по умолчанию сохраняет её туда)
void restoreWiFiFromNVS()
{
  wifi_config_t conf;
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK || conf.sta.ssid[0] == 0) return;
  char s[33], p[65];
  memcpy(s, conf.sta.ssid, 32); s[32] = 0;
  memcpy(p, conf.sta.password, 64); p[64] = 0;
  strlcpy(mydata.ssid, s, sizeof(mydata.ssid));
  strlcpy(mydata.wifi_pass, p, sizeof(mydata.wifi_pass));
  fd.updateNow();
  log_add('W', "WiFi credentials restored from NVS: %s", mydata.ssid);
}

bool initWiFi()
{
  WiFi.mode(WIFI_STA);  // нужен запущенный WiFi, чтобы прочитать сеть из NVS
  if (mydata.ssid[0] == '\0') restoreWiFiFromNVS();
  if (mydata.ssid[0] == '\0') {
    Serial.println("SSID not defined");
    return false;
  }
  char HOSTNAME[30];
  sprintf_P(HOSTNAME, (PGM_P)F("%S-%llX"), YOUR_HOSTNAME, ESP.getEfuseMac());
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(mydata.ssid, mydata.wifi_pass);
  Serial.println("Подключаемся к WiFi...");
  unsigned long currentMillis = millis();
  previousMillis = currentMillis;
  while (WiFi.status() != WL_CONNECTED) {
    currentMillis = millis();
    if (currentMillis - previousMillis >= 10000) {
      Serial.println("Ошибка подключения к WIFI");
      return false;
    }
    delay(50);
  }
  Serial.println(WiFi.localIP());
  mydata.ap_mode = false;
  return true;
}

void WiFiConnect_APcreate()
{
  if (initWiFi()) {
    Serial.println("WiFi успешно подключен");
    ap_show_scroll = false;
  } else {
    char HOSTNAME[30];
    sprintf_P(HOSTNAME, (PGM_P)F("%S-%llX"), YOUR_HOSTNAME, ESP.getEfuseMac());
    log_add('W', "WiFi not connected, creating AP");
    Serial.println("WiFi не подключен, создаем точку");
    WiFi.mode(WIFI_AP);
    WiFi.softAP(HOSTNAME);
    mydata.ap_mode = true;

    IPAddress IP = WiFi.softAPIP();
    Serial.print("AP IP address: ");
    Serial.println(IP);
  }
}

void WiFiAutoReconnectFromAP()
{
  static uint32_t lastTry = 0;
  static uint32_t tryStarted = 0;
  static bool trying = false;
  if (!mydata.ap_mode || mydata.ssid[0] == '\0') return;
  uint32_t now = millis();
  if (WiFi.status() == WL_CONNECTED) {
    String ip = WiFi.localIP().toString();
    log_add('I', "WiFi connected from AP: %s ip=%s", mydata.ssid, ip.c_str());
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    mydata.ap_mode = false;
    ap_show_scroll = false;
    trying = false;
    ntp_request = true;  // синхронизирует networkTask, не блокируя этот цикл
    return;
  }
  if (trying) {
    if (now - tryStarted > 15000UL) {
      char HOSTNAME[30];
      sprintf_P(HOSTNAME, (PGM_P)F("%S-%llX"), YOUR_HOSTNAME, ESP.getEfuseMac());
      WiFi.disconnect(false);
      WiFi.mode(WIFI_AP);
      WiFi.softAP(HOSTNAME);
      trying = false;
      log_add('W', "WiFi retry failed, AP active");
    }
    return;
  }
  if (now - lastTry < 60000UL) return;
  lastTry = now;
  // Пока к точке доступа кто-то подключён (например, настраивает WiFi) — не переключаем
  // режим: попытка подключения в AP_STA может сменить канал и разорвать связь с клиентом
  if (WiFi.softAPgetStationNum() > 0) return;
  tryStarted = now;
  trying = true;
  char HOSTNAME[30];
  sprintf_P(HOSTNAME, (PGM_P)F("%S-%llX"), YOUR_HOSTNAME, ESP.getEfuseMac());
  WiFi.mode(WIFI_AP_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.begin(mydata.ssid, mydata.wifi_pass);
  log_add('I', "WiFi retry from AP: %s", mydata.ssid);
}

bool forgetWiFi() {
  mydata.ssid[0] = '\0';
  mydata.pass_v1[0] = '\0';
  mydata.wifi_pass[0] = '\0';
  fd.updateNow();
  WiFi.disconnect(false, true);  // стереть сеть и из NVS, иначе restoreWiFiFromNVS вернёт её
  return true;
}
void OtaUpdate()
{
  char otaHostname[30];
  sprintf_P(otaHostname, (PGM_P)F("%S"), YOUR_HOSTNAME);

  ArduinoOTA.setHostname(otaHostname);
  ArduinoOTA.setPassword(webPass);   // пароль прошивки по сети = пароль веб-интерфейса (upload_flags = --auth=...)
  ArduinoOTA.onStart([]() {
    fd.updateNow();   // настройки пишутся с задержкой — сохранить до перезагрузки
    String type;
    if (ArduinoOTA.getCommand() == U_FLASH)
      type = "sketch";
    else
      type = "filesystem";
    Serial.println("Start updating " + type);
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("\nEnd");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("Progress: %u%%\r", total ? (unsigned)(progress * 100ULL / total) : 0);
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("Error[%u]: ", error);
    if (error == OTA_AUTH_ERROR) Serial.println("Auth Failed");
    else if (error == OTA_BEGIN_ERROR) Serial.println("Begin Failed");
    else if (error == OTA_CONNECT_ERROR) Serial.println("Connect Failed");
    else if (error == OTA_RECEIVE_ERROR) Serial.println("Receive Failed");
    else if (error == OTA_END_ERROR) Serial.println("End Failed");
  });
  ArduinoOTA.begin();
  Serial.println("Ready");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());
}

// Смена даты в полночь (между синхронизациями NTP дату больше никто не обновляет)
void advanceDate()
{
  if (dayOfMonth < 1) return;   // дата ещё не получена
  static const byte dim[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  byte days = dim[month % 12];
  if (month == 1 && year % 4 == 0) days = 29;   // 2000–2099: каждый 4-й год високосный
  if (++dayOfMonth > days) {
    dayOfMonth = 1;
    if (++month > 11) {
      month = 0;
      year = (year + 1) % 100;
    }
  }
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

// ---------- Яркость индикаторов: уровни по освещённости ----------

// Уровни по умолчанию: пороги прежней таблицы lux_ranges, яркость — из brigh_values варианта ламп
void setBrightDefaults()
{
  static const uint16_t lux[num_ranges] = {0, 15, 50, 100, 300, 700};
  mydata.bright_auto = 1;
  mydata.bright_manual = 100;      // без датчика — полная яркость, как было раньше
  mydata.bright_levels = num_ranges;
  mydata.bright_hyst = 10;
  memset(mydata.bright_lux, 0, sizeof(mydata.bright_lux));
  memset(mydata.bright_pct, 0, sizeof(mydata.bright_pct));
  for (byte i = 0; i < num_ranges; i++) {
    mydata.bright_lux[i] = lux[i];
    mydata.bright_pct[i] = (brigh_values[i] * 100 + 127) / 255;
  }
}

// Подсветка WS2812 по умолчанию: пороги и яркость прежней таблицы диапазонов (10/30/60/100/150/200 из 255)
void setLedDefaults()
{
  static const uint16_t lux[num_ranges] = {0, 15, 50, 100, 300, 700};
  static const byte val[num_ranges] = {10, 30, 60, 100, 150, 200};
  mydata.led_manual = 40;
  mydata.led_levels = num_ranges;
  mydata.led_hyst = 10;
  memset(mydata.led_lux, 0, sizeof(mydata.led_lux));
  memset(mydata.led_pct, 0, sizeof(mydata.led_pct));
  for (byte i = 0; i < num_ranges; i++) {
    mydata.led_lux[i] = lux[i];
    mydata.led_pct[i] = (val[i] * 100 + 127) / 255;
  }
}

// Сортировка уровней по порогу (вызывается при построении страницы и загрузке).
// В action() не сортируем, чтобы индексы полей на открытой странице не разъезжались.
// cur — текущий уровень, следует за своим порогом при перестановке.
bool sortLevels(uint16_t* lux, byte* pct, byte n, byte& cur)
{
  bool changed = false;
  for (byte i = 1; i < n; i++) {
    for (byte j = i; j > 0 && lux[j] < lux[j - 1]; j--) {
      uint16_t l = lux[j]; lux[j] = lux[j - 1]; lux[j - 1] = l;
      byte p = pct[j]; pct[j] = pct[j - 1]; pct[j - 1] = p;
      if (cur == j) cur = j - 1;
      else if (cur == j - 1) cur = j;
      changed = true;
    }
  }
  if (lux[0] != 0) { lux[0] = 0; changed = true; }
  return changed;
}

bool sortBrightLevels() { return sortLevels(mydata.bright_lux, mydata.bright_pct, mydata.bright_levels, bright_level); }
bool sortLedLevels() { return sortLevels(mydata.led_lux, mydata.led_pct, mydata.led_levels, led_level); }

// Яркость в % -> 0..255 (инверсию для IV делает nixiePwmValue)
uint8_t pctToBright(byte pct)
{
  if (pct > 100) pct = 100;
  return (pct * 255 + 50) / 100;
}

// Выбор уровня по освещённости. Не зависит от порядка уровней в массиве.
// Гистерезис: остаёмся на текущем уровне cur, пока lux в его полосе, расширенной на hyst %.
byte selectLevel(int lux, const uint16_t* luxArr, byte n, byte cur, byte hyst)
{
  if (lux < 0) lux = 0;
  byte best = 0;
  for (byte i = 0; i < n; i++)
    if ((uint32_t)lux >= luxArr[i] && luxArr[i] >= luxArr[best]) best = i;
  if (cur >= n || cur == best) return best;
  uint32_t h = hyst;
  uint32_t lo = luxArr[cur];
  uint32_t hi = UINT32_MAX;
  for (byte i = 0; i < n; i++)
    if (luxArr[i] > lo && luxArr[i] < hi) hi = luxArr[i];
  uint32_t l100 = (uint32_t)lux * 100;
  bool above_lo = l100 >= lo * (100 - h);
  bool below_hi = (hi == UINT32_MAX) || l100 < hi * (100 + h);
  return (above_lo && below_hi) ? cur : best;
}

// Плавный переход: за шаг 1/4 оставшейся разницы (но не меньше 1)
int fadeTo(int cur, int target)
{
  if (cur < 0) return target;
  if (cur == target) return cur;
  int d = (target - cur) / 4;
  if (d == 0) d = (target > cur) ? 1 : -1;
  return cur + d;
}

// Вызывается каждые 100 мс из loop2. Освещённость обновляет vemlTask.
void AutoBrightness()
{
  uint32_t now = millis();
  // подсветка WS2812 («По датчику» — mydata.veml_enable); саму яркость выставляет ws2812Task
  bool ledSensor = mydata.veml_enable && veml_ok;
  if (ledSensor) led_level = selectLevel(vemllux, mydata.led_lux, mydata.led_levels, led_level, mydata.led_hyst);
  if (led_preview && now - led_preview_start > 3000) led_preview = false;
  byte lp;
  if (led_preview) lp = led_preview_pct;
  else if (ledSensor) lp = mydata.led_pct[led_level];
  else lp = mydata.led_manual;
  led_target_pct = lp;
  led_bright = fadeTo(led_bright, pctToBright(lp));

  // индикаторы
  if (offtime_active) {        // ночное отключение: ШИМ гасит loop1/loop2, после него — заново
    bright_duty = -1;
    return;
  }
  bool sensor = mydata.bright_auto && veml_ok;
  if (sensor) bright_level = selectLevel(vemllux, mydata.bright_lux, mydata.bright_levels, bright_level, mydata.bright_hyst);
  if (bright_preview && now - bright_preview_start > 3000) bright_preview = false;
  byte pct;
  if (bright_preview) pct = bright_preview_pct;                          // предпросмотр при настройке
  else if (sensor) pct = mydata.bright_pct[bright_level];
  else pct = mydata.bright_manual;
  bright_target_pct = pct;
  bright_duty = fadeTo(bright_duty, pctToBright(pct));
  ledcWrite(PWM_CHANNEL, nixiePwmValue(bright_duty));
}

void startBrightPreview(byte pct)
{
  bright_preview = true;
  bright_preview_start = millis();
  bright_preview_pct = pct;
}

void startLedPreview(byte pct)
{
  led_preview = true;
  led_preview_start = millis();
  led_preview_pct = pct;
}

bool vemlInit(bool log_result) {
  Wire.begin();          // без этого первая проверка шины при загрузке не проходит, датчик находился только через ~60 с
  Wire.setTimeOut(50);
  Wire.beginTransmission(VEML7700_I2CADDR_DEFAULT);
  if (Wire.endTransmission() != 0) {
    veml_ok = false;
    if (log_result) log_add('W', "VEML7700 not found, lux disabled");
    return false;
  }
  if (!veml_initialized) {
    veml_ok = veml.begin();
    veml_initialized = veml_ok;
  } else {
    veml_ok = true;
  }
  if (veml_ok) {
    veml.setLowThreshold(10000);
    veml.setHighThreshold(20000);
    veml.interruptEnable(true);
    if (log_result) log_add('I', "VEML7700 init OK");
  } else if (log_result) {
    log_add('W', "VEML7700 not found, lux disabled");
  }
  return veml_ok;
}

bool vemlRecover(bool log_result) {
  Wire.end();
  delay(10);
  Wire.begin();
  delay(10);
  return vemlInit(log_result);
}
/*
void IRAM_ATTR brightness_timer()
{
  timer0=true;
}
*/
void IRAM_ATTR second_timer()
{
  portENTER_CRITICAL_ISR(&secondTimerMux);
  second_ticks++;
  portEXIT_CRITICAL_ISR(&secondTimerMux);
}

void IRAM_ATTR ws2812_timer_isr()
{
  ws2812_hw_ticks++;
  if (ws2812TaskHandle != NULL) {
    BaseType_t higherPriorityTaskWoken = pdFALSE;
    vTaskNotifyGiveFromISR(ws2812TaskHandle, &higherPriorityTaskWoken);
    if (higherPriorityTaskWoken) portYIELD_FROM_ISR();
  }
}

void IRAM_ATTR veml_timer_isr()
{
  if (vemlTaskHandle != NULL) {
    BaseType_t higherPriorityTaskWoken = pdFALSE;
    vTaskNotifyGiveFromISR(vemlTaskHandle, &higherPriorityTaskWoken);
    if (higherPriorityTaskWoken) portYIELD_FROM_ISR();
  }
}

void init_timers(){
  /*
  Timer0_Cfg = timerBegin(0, 80, true);
  timerAttachInterrupt(Timer0_Cfg, &brightness_timer, true);
  timerAlarmWrite(Timer0_Cfg, 2000000, true);
  timerAlarmEnable(Timer0_Cfg);
*/
  Timer1_Cfg = timerBegin(1, 80, true);
  timerAttachInterrupt(Timer1_Cfg, &second_timer, true);
  timerAlarmWrite(Timer1_Cfg, 1000000, true);
  timerAlarmEnable(Timer1_Cfg);

  ws2812Timer = timerBegin(2, 80, true);
  timerAttachInterrupt(ws2812Timer, &ws2812_timer_isr, true);
  timerAlarmWrite(ws2812Timer, 30000, true);
  timerAlarmEnable(ws2812Timer);

  vemlTimer = timerBegin(3, 80, true);
  timerAttachInterrupt(vemlTimer, &veml_timer_isr, true);
  timerAlarmWrite(vemlTimer, 1000000, true);   // опрос VEML7700 раз в секунду
  timerAlarmEnable(vemlTimer);
}

#if defined(IV_13) || defined(IV_20)
uint16_t getCharCode(char symb)
{
  uint8_t code = (uint8_t)symb;
  if (code < 32 || code > 176) return 0;
  if (code >= 97 && code <= 175) {
    if (code <= 122) code -= 32;
    else code -= 26;
  }
  if (code == 176) code -= 75;
#ifdef IV_20
  if (code >= '0' && code <= '9') return iv20DigitMap[code - '0'];
  if (code == '-') return IV20_SEG_MID;
  if (code == '%') return IV20_SEG_UPPER_DIAG | IV20_SEG_LOWER_DIAG;
  if (code == 'C') return IV20_SEG_TOP | IV20_SEG_UL | IV20_SEG_LL | IV20_SEG_BOTTOM;
  return 0;
#else
  return pgm_read_byte(_segCharMap + (code - 32));
#endif
}

void iv13ApplyDisplaySymbols(char out[], bool allowTransition)
{
  if (display == 0 || mydata.ap_mode || (!allowTransition && (off_effects != 0 || on_effects != 0))) return;

  int firstDigit = -1;
  int lastDigit = -1;
  for (byte i = 0; i < 6; i++) {
    if (out[i] >= '0' && out[i] <= '9') {
      if (firstDigit < 0) firstDigit = i;
      lastDigit = i;
    }
  }

  if (lamp_dot_hv31 && firstDigit > 0) out[firstDigit - 1] = '-';

  if (lamp_celsius_hv31 || lamp_percent_hv32) {
    char unit = lamp_percent_hv32 ? '%' : 'C';
    if (lastDigit >= 0 && lastDigit < 5) out[lastDigit + 1] = unit;
    else if (firstDigit > 0 && out[firstDigit - 1] == ' ') out[firstDigit - 1] = unit;
  }
}

void iv13CharsFromNixie(const int src[], char out[], bool symbols, bool allowTransition)
{
  for (byte i = 0; i < 6; i++) {
    if (src[i] >= 0 && src[i] <= 9) out[i] = '0' + src[i];
    else out[i] = ' ';
  }
  out[6] = '\0';
  if (mydata.ap_mode) {
    for (byte i = 0; i < 6; i++) out[i] = ' ';
  } else if (!time_synced && display == 0) {
    for (byte i = 0; i < 6; i++) out[i] = '-';   // время ещё не получено с NTP
  } else if (symbols) {
    iv13ApplyDisplaySymbols(out, allowTransition);
  }
}

void set_dec_buffer()
{
  if (seg_anim_active) return;
  iv13CharsFromNixie(Nixie, buffer, true, false);
#ifdef IV_20
  for (byte i = 0; i < 6; i++) iv20_tube_buffer[i] = getCharCode(buffer[i]);
#else
  for (byte i = 0; i < 6; i++) dec_buffer[i] = getCharCode(buffer[i]);
#endif
}

#ifdef IV_20
void set_iv20_dec_buffer()
{
  memset(dec_buffer, 0, sizeof(dec_buffer));
  for (byte tube = 0; tube < 6; tube++) {
    uint16_t pattern = iv20_tube_buffer[tube];
    for (byte pin = 0; pin <= 10; pin++) {
      if (pin == 5) continue;
      if (pattern & (1UL << pin)) {
        byte bit = tube * 10 + (pin > 5 ? pin - 1 : pin);
        dec_buffer[bit >> 3] |= (1 << (bit & 7));
      }
    }
  }
}
#endif

byte randomPatternBit(uint16_t mask)
{
  byte count = 0;
  for (byte bit = 0; bit < 16; bit++) if (mask & (1UL << bit)) count++;
  if (count == 0) return 0;
  byte target = random(count);
  for (byte bit = 0; bit < 16; bit++) {
    if (mask & (1UL << bit)) {
      if (target == 0) return bit;
      target--;
    }
  }
  return 0;
}

void setTubeDot(byte tube)
{
  if (tube >= 6) return;
#ifdef IV_20
  iv20_tube_buffer[tube] |= IV20_SEG_DOT;
#else
  dec_buffer[tube] |= 0b00000001;
#endif
}

void RunDots()
{
  // «случайная» анимация меняет только текущую, сохранённую настройку не трогает
  if (!mydata.dots_switch) dots_anim_cur = mydata.iv13_dots_anim;
  else if (DotRandomTimer.isReady()) dots_anim_cur = random(0, 3);
  if (display != 0 || !timeon) return;

  byte first = mydata.seconds_switch ? 0 : 1;
  byte last = mydata.seconds_switch ? 5 : 4;
  if (dmoove < first || dmoove > last) dmoove = dmooveright ? first : last;

  switch (dots_anim_cur) {
    case 0:
      if (DotTimer.isReady()) {
        if (dmooveright) dmoove++;
        if (dmooveleft) dmoove--;
        if (dmoove >= last) {
          dmoove = last;
          dmooveleft = true;
          dmooveright = false;
        }
        if (dmoove <= first) {
          dmoove = first;
          dmooveleft = false;
          dmooveright = true;
        }
      }
      setTubeDot(dmoove);
      break;
    case 1:
      if (second & 0x01) {
        setTubeDot(2);
        setTubeDot(3);
      }
      break;
    case 2:
      if (second & 0x01) setTubeDot(2);
      else setTubeDot(3);
      break;
  }
}
#endif

void UpdateDisplay()
{
#if defined(IV_13) || defined(IV_20)
  set_dec_buffer();
  RunDots();
#ifdef IV_20
  set_iv20_dec_buffer();
#endif
  hspi->beginTransaction(SPISettings(100000, MSBFIRST, SPI_MODE3));
#ifdef IV_20
  for (int8_t i = 7; i >= 0; i--) hspi->transfer(dec_buffer[i]);
#else
  for (int8_t i = 5; i >= 0; i--) hspi->transfer(dec_buffer[i]);
#endif
  hspi->endTransaction();
  CS_ON_HSPI;
  CS_OFF_HSPI;
  return;
#else
  uint32_t hv5222_1 = 0, hv5222_2 = 0, hv5222_3 = 0;

  bufer[5] = masshv5522[Nixie[5]];
  bufer[4] = masshv5522[Nixie[4]];
  bufer[3] = masshv5522[Nixie[3]];
  bufer[2] = masshv5522[Nixie[2]];
  bufer[1] = masshv5522[Nixie[1]];
  bufer[0] = masshv5522[Nixie[0]];

  if (mydata.ap_mode) {
    bufer[0] = bufer[1] = bufer[2] = bufer[3] = bufer[4] = bufer[5] = 0;
  }

  #ifdef IN_18
  if (display == 0 && timeon && !mydata.seconds_switch) {
    bufer[0] = 0;
    bufer[5] = 0;
  }
  #endif

#ifdef IN_14
  if ((display == 0) && timeon)
  {
    if (DotTimer.isReady())
    {
      if (dmooveright)
      {
        dmoove++;
      }
      if (dmooveleft)
      {
        dmoove--;
      }
      if (dmoove >= 11)
      {
        dmoove = 11;
        dmooveleft = true;
        dmooveright = false;
      }
      if (dmoove <= 0)
      {
        dmoove = 0;
        dmooveleft = false;
        dmooveright = true;
      }
      // Serial.println(dmoove);
    }
    bufer[buferDot[dmoove]] |= (1 << DotMooveBufer[dmoove]);
  }
  hv5222_3 |= (bufer[5] << 20);
  hv5222_2 |= (bufer[2] << 26) | (bufer[3] << 14) | bufer[4];
  hv5222_1 |= (bufer[0] << 20) | (bufer[1] << 8) | (bufer[2] >> 6);
  if (lamp_celsius_hv31) hv5222_2 |= (1 << 13);//C
  if (lamp_percent_hv32) hv5222_2 |= (1 << 12);//%
  if (lamp_dot_hv31) hv5222_1 |= (1 << 6);//-
  if (lamp_plus_hv32) hv5222_1 |= (1 << 7);//+
#endif

  hspi->beginTransaction(SPISettings(100000, MSBFIRST, SPI_MODE2));
  CS_OFF_HSPI;

  #ifdef IN_14
  hspi->transfer32(hv5222_3);
  hspi->transfer32(hv5222_2);
  hspi->transfer32(hv5222_1);
  #endif

  #ifdef IN_18
  hv5222_2 = (bufer[3] << 20) | (bufer[4] << 10) | bufer[5];
  hv5222_1 = (bufer[0] << 20) | (bufer[1] << 10) | bufer[2];
  if (lamp_celsius_hv31) hv5222_2 |= (1UL << 30);
  if (lamp_percent_hv32) hv5222_2 |= (1UL << 31);
  if (lamp_dot_hv31) hv5222_1 |= (1UL << 30);
  if (lamp_plus_hv32) hv5222_1 |= (1UL << 31);
  hspi->transfer32(hv5222_2);
  hspi->transfer32(hv5222_1);
  #endif

  hspi->endTransaction();
  CS_ON_HSPI;
#endif
}

void SetNixieBufer()
{
  if (mydata.seconds_switch) {
    NixieBuffer[0] = newhour / 10;
    NixieBuffer[1] = newhour % 10;
    NixieBuffer[2] = newminute / 10;
    NixieBuffer[3] = newminute % 10;
    NixieBuffer[4] = newsecond / 10;
    NixieBuffer[5] = newsecond % 10;
  } else {
    NixieBuffer[0] = 10;
    NixieBuffer[1] = newhour / 10;
    NixieBuffer[2] = newhour % 10;
    NixieBuffer[3] = newminute / 10;
    NixieBuffer[4] = newminute % 10;
    NixieBuffer[5] = 10;
  }
}

void SetNixie()
{
  if (mydata.seconds_switch) {
    Nixie[0] = hour / 10;
    Nixie[1] = hour % 10;
    Nixie[2] = minute / 10;
    Nixie[3] = minute % 10;
    Nixie[4] = second / 10;
    Nixie[5] = second % 10;
  } else {
    Nixie[0] = 10;
    Nixie[1] = hour / 10;
    Nixie[2] = hour % 10;
    Nixie[3] = minute / 10;
    Nixie[4] = minute % 10;
    Nixie[5] = 10;
  }
}