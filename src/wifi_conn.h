// WiFi: подключение, точка доступа, переподключение, «забыть сеть»
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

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
  settingsWriteNow();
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
  // без энергосбережения Wi-Fi: в нём часы просыпаются только к маякам точки доступа (~100 мс), и каждое
  // подтверждение TCP ждёт маяка — передача на сервер управления шла 1,8 КБ за 100 мс. Часы питаются от сети
  WiFi.setSleep(false);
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
  WiFi.setSleep(false);
  WiFi.begin(mydata.ssid, mydata.wifi_pass);
  log_add('I', "WiFi retry from AP: %s", mydata.ssid);
}

bool forgetWiFi() {
  mydata.ssid[0] = '\0';
  mydata.pass_v1[0] = '\0';
  mydata.wifi_pass[0] = '\0';
  settingsWriteNow();
  WiFi.disconnect(false, true);  // стереть сеть и из NVS, иначе restoreWiFiFromNVS вернёт её
  return true;
}
