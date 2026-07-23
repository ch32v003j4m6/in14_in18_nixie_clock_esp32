void TimeUpdate()
{
  bool ok = timeClient.update();
  log_add('I', "NTP update: %s h=%d m=%d s=%d GMT=%d server=%s",
          ok ? "OK" : "FAIL",
          timeClient.getHours(), timeClient.getMinutes(), timeClient.getSeconds(),
          mydata.GMT, mydata.NTPserver);
  if (timeClient.getHours() != 0 || timeClient.getMinutes() != 0 || timeClient.getSeconds() != 0) {
    hour = timeClient.getHours();
    minute = timeClient.getMinutes();
    second = timeClient.getSeconds();
  }

  time_t epochTime = timeClient.getEpochTime();
  struct tm* ntpTime = gmtime(&epochTime);
  if (ntpTime) {
    day = ntpTime->tm_mday;
    dayOfMonth = ntpTime->tm_mday;
    month = ntpTime->tm_mon;
    year = ntpTime->tm_year - 100;
  }

  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)){
    Serial.println("Failed to obtain time");
    return;
  }
  if (timeinfo.tm_hour >= 0 && timeinfo.tm_min >= 0 && timeinfo.tm_sec >= 0) {
    hour = timeinfo.tm_hour;
    minute = timeinfo.tm_min;
    second = timeinfo.tm_sec;
    day = timeinfo.tm_mday;
    month = timeinfo.tm_mon;
    year = timeinfo.tm_year;
    year = year % 100;
  }
}

void NTPClientUpdate()
{
  timeClient.setPoolServerName(mydata.NTPserver);
  timeClient.setTimeOffset(3600 * mydata.GMT);
  TimeUpdate();
}

bool initWiFi()
{
  if (mydata.ssid[0] == '\0') {
    Serial.println("SSID not defined");
    return false;
  }
  char HOSTNAME[30];
  sprintf_P(HOSTNAME, (PGM_P)F("%S-%llX"), YOUR_HOSTNAME, ESP.getEfuseMac());
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(mydata.ssid, mydata.pass);
  Serial.println("Подключаемся к WiFi...");
  unsigned long currentMillis = millis();
  previousMillis = currentMillis;
  while (WiFi.status() != WL_CONNECTED) {
    currentMillis = millis();
    if (currentMillis - previousMillis >= 10000) {
      Serial.println("Ошибка подключения к WIFI");
      return false;
    }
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
    if (mydata.ntp_sync_enable) NTPClientUpdate();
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
  tryStarted = now;
  trying = true;
  char HOSTNAME[30];
  sprintf_P(HOSTNAME, (PGM_P)F("%S-%llX"), YOUR_HOSTNAME, ESP.getEfuseMac());
  WiFi.mode(WIFI_AP_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.begin(mydata.ssid, mydata.pass);
  log_add('I', "WiFi retry from AP: %s", mydata.ssid);
}

bool forgetWiFi() {
  mydata.ssid[0] = '\0';
  mydata.pass[0] = '\0';
  fd.updateNow();
  return true;
}
void OtaUpdate()
{
  char otaHostname[30];
  sprintf_P(otaHostname, (PGM_P)F("%S"), YOUR_HOSTNAME);

  ArduinoOTA.setHostname(otaHostname);
  ArduinoOTA.onStart([]() {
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
    Serial.printf("Progress: %u%%\r", (progress / (total / 100)));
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
  }
}

uint8_t brigh_value_indi(uint16_t veml_value, int lux_min[], int lux_max[], uint8_t brigh_values[], uint8_t prev_brigh_value) {
  for (byte i = 0; i < num_ranges; i++) {
    if (veml_value >= lux_min[i] && veml_value <= lux_max[i]) {
      return prev_brigh_value = brigh_values[i];
    }
  }
  return prev_brigh_value;
}

bool vemlInit(bool log_result) {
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
  ws2812_timer_flag = true;
  ws2812_hw_ticks++;
  if (ws2812TaskHandle != NULL) {
    BaseType_t higherPriorityTaskWoken = pdFALSE;
    vTaskNotifyGiveFromISR(ws2812TaskHandle, &higherPriorityTaskWoken);
    if (higherPriorityTaskWoken) portYIELD_FROM_ISR();
  }
}

void IRAM_ATTR veml_timer_isr()
{
  veml_timer_flag = true;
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
  timerAlarmWrite(vemlTimer, 10000000, true);
  timerAlarmEnable(vemlTimer);
}

#ifdef IV_13
uint8_t getCharCode(char symb)
{
  uint8_t code = (uint8_t)symb;
  if (code < 32 || code > 176) return 0;
  if (code >= 97 && code <= 175) {
    if (code <= 122) code -= 32;
    else code -= 26;
  }
  if (code == 176) code -= 75;
  return pgm_read_byte(_segCharMap + (code - 32));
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
  } else if (symbols) {
    iv13ApplyDisplaySymbols(out, allowTransition);
  }
}

void set_dec_buffer()
{
  if (seg_anim_active) return;
  iv13CharsFromNixie(Nixie, buffer, true, false);
  for (byte i = 0; i < 6; i++) dec_buffer[i] = getCharCode(buffer[i]);
}

void RunDots()
{
  if (mydata.dots_switch && DotRandomTimer.isReady()) mydata.iv13_dots_anim = random(0, 3);
  if (display != 0 || !timeon) return;

  byte first = mydata.seconds_switch ? 0 : 1;
  byte last = mydata.seconds_switch ? 5 : 4;
  if (dmoove < first || dmoove > last) dmoove = dmooveright ? first : last;

  switch (mydata.iv13_dots_anim) {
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
      if (dmoove >= 0 && dmoove < 6) dec_buffer[dmoove] |= 0b00000001;
      break;
    case 1:
      if (second & 0x01) {
        dec_buffer[2] |= 0b00000001;
        dec_buffer[3] |= 0b00000001;
      }
      break;
    case 2:
      if (second & 0x01) dec_buffer[2] |= 0b00000001;
      else dec_buffer[3] |= 0b00000001;
      break;
  }
}
#endif

void UpdateDisplay()
{
#ifdef IV_13
  set_dec_buffer();
  RunDots();
  hspi->beginTransaction(SPISettings(100000, MSBFIRST, SPI_MODE3));
  for (int8_t i = 5; i >= 0; i--) hspi->transfer(dec_buffer[i]);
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