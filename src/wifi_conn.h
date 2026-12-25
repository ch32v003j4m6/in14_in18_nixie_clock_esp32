// WiFi: подключение к основной или резервной сети, переподключение, своя точка доступа, «забыть сеть»
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.
//
// Поведение (wifiService, вызывается из loop1 постоянно):
//  - сетей две: основная (mydata.ssid) и резервная (mydata.ssid2), какую пробовать первой — mydata.wifi_prio.
//    Попытка — поиск сети и подключение (до WIFI_TRY_MS). Не вышло с первой — сразу вторая; не вышло ни с
//    одной — пауза: первые 5 минут без сети — 5 с, до часа — 30 с, дольше — 60 с. Так часы находят роутер,
//    даже если тот был выключен часами. Встроенное автопереподключение библиотеки выключено (после некоторых
//    ошибок, например отказа авторизации, пока роутер загружается, оно прекращает попытки насовсем);
//  - подключены к неприоритетной сети — раз в WIFI_PREF_CHECK_MS поиск приоритетной (фоновое сканирование);
//    нашлась с нормальным сигналом — переход на неё. Переход не удался (например, неверный пароль) —
//    проверки реже, до раза в час, чтобы не рвать связь каждые 5 минут;
//  - сети нет дольше WIFI_AP_AFTER_MS — включается своя точка доступа (чтобы, например, ввести новую
//    сеть), попытки подключиться продолжаются. Пока к точке кто-то подключён, попытки реже
//    (раз в WIFI_AP_CLIENT_TRY_MS): попытка меняет канал радио и рвёт связь с телефоном;
//  - сеть появилась — точка доступа выключается;
//  - ни одна сеть не задана — только точка доступа.
// Пароль точки доступа — WIFI_AP_PASSWORD (cloud_secrets.h, не меньше 8 символов), без него точка открытая.
// Индикатор во всех случаях показывает время; режим точки доступа — красная подсветка (ws2812.h).

#define WIFI_TRY_MS            15000UL            // попытка подключения
#define WIFI_AP_AFTER_MS       (5UL * 60 * 1000)  // нет сети столько — своя точка доступа
#define WIFI_AP_CLIENT_TRY_MS  (10UL * 60 * 1000) // к точке подключён телефон — попытка не чаще
#define WIFI_PREF_CHECK_MS     (5UL * 60 * 1000)  // на неприоритетной сети — искать приоритетную
#define WIFI_PREF_CHECK_MAX_MS (60UL * 60 * 1000)
#define WIFI_PREF_MIN_RSSI     -78                // слабее — не переходить
#define WIFI_TEST_SSID         "nixie-wifi-test-absent"   // проверка: сеть, которой нет (web_actions.h)

volatile bool wifiNetBack = false;     // сеть вернулась после долгого перерыва (networkTask обновит данные)
uint32_t wifiDownSince = 0;            // millis начала перерыва, 0 — сеть есть
uint32_t wifiOutages = 0;              // перерывов с момента загрузки
uint32_t wifiLastOutageS = 0;          // длительность последнего перерыва, с
volatile uint8_t wifiLastReason = 0;   // причина последнего отключения (wifi_err_reason_t)
int8_t wifiCurNet = -1;                // подключены: 0 — основная сеть, 1 — резервная; -1 — нет
static byte wifiNet = 0;               // сеть следующей (текущей) попытки
static uint32_t wifiTryStarted = 0, wifiNextTry = 0, wifiTries = 0;
static bool wifiTrying = false;
static bool wifiSwitching = false;     // переход на приоритетную сеть — это не обрыв
static uint32_t wifiPrefAt = 0, wifiPrefMs = WIFI_PREF_CHECK_MS;
static bool wifiPrefScan = false;
static uint32_t wifiTestUntil = 0;     // проверка: до этого момента подключаться к несуществующей сети

// проверка «перезагрузка без сети»: переживает программный сброс
RTC_NOINIT_ATTR static uint32_t wifiTestMagic;
RTC_NOINIT_ATTR static uint32_t wifiTestBootS;
#define WIFI_TEST_MAGIC 0x57465431UL

static inline uint32_t wifiNz(uint32_t v) { return v ? v : 1; }   // 0 в отметках — «нет»
static const char* wifiReason(uint8_t r) { return r ? WiFi.disconnectReasonName((wifi_err_reason_t)r) : "-"; }

static const char* wifiSsidOf(byte i) { return i ? mydata.ssid2 : mydata.ssid; }
static const char* wifiPassOf(byte i) { return i ? mydata.wifi_pass2 : mydata.wifi_pass; }
static bool wifiHas(byte i) { return wifiSsidOf(i)[0] != '\0'; }
static bool wifiAny() { return wifiHas(0) || wifiHas(1); }
static bool wifiBoth() { return wifiHas(0) && wifiHas(1); }
static byte wifiFirst() { byte p = mydata.wifi_prio ? 1 : 0; return wifiHas(p) ? p : 1 - p; }   // приоритетная из заданных
static const char* wifiNetName(int8_t i) { return i == 0 ? "main" : i == 1 ? "backup" : "-"; }

static void wifiHostname(char* out)
{
  sprintf_P(out, (PGM_P)F("%S-%llX"), YOUR_HOSTNAME, ESP.getEfuseMac());
}

static bool wifiTestActive()
{
  if (wifiTestUntil && (int32_t)(millis() - wifiTestUntil) >= 0) {
    wifiTestUntil = 0;
    log_add('W', "WiFi test: over, connecting to the real network");
  }
  return wifiTestUntil != 0;
}

// Если сети в настройках потеряны — берём последнюю сеть, которую ESP32 сам хранит в NVS
// (WiFi.begin(ssid, pass) по умолчанию сохраняет её туда)
void restoreWiFiFromNVS()
{
  wifi_config_t conf;
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK || conf.sta.ssid[0] == 0) return;
  if (!strcmp((const char*)conf.sta.ssid, WIFI_TEST_SSID)) return;
  char s[33], p[65];
  memcpy(s, conf.sta.ssid, 32); s[32] = 0;
  memcpy(p, conf.sta.password, 64); p[64] = 0;
  strlcpy(mydata.ssid, s, sizeof(mydata.ssid));
  strlcpy(mydata.wifi_pass, p, sizeof(mydata.wifi_pass));
  settingsWriteNow();
  log_add('W', "WiFi credentials restored from NVS: %s", mydata.ssid);
}

static void wifiApStart(bool withSta)
{
  char name[30];
  wifiHostname(name);
  WiFi.mode(withSta ? WIFI_AP_STA : WIFI_AP);
#ifdef WIFI_AP_PASSWORD
  bool locked = strlen(WIFI_AP_PASSWORD) >= 8;
  if (locked) WiFi.softAP(name, WIFI_AP_PASSWORD);
  else WiFi.softAP(name);
#else
  bool locked = false;
  WiFi.softAP(name);
#endif
  mydata.ap_mode = true;
  log_add('W', "WiFi: own access point %s on (%s), IP %s", name, locked ? "WPA2" : "open",
          WiFi.softAPIP().toString().c_str());
}

static void wifiApStop()
{
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  mydata.ap_mode = false;
  log_add('I', "WiFi: own access point off");
}

static void wifiTry()
{
  const char* ssid = wifiTestActive() ? WIFI_TEST_SSID : wifiSsidOf(wifiNet);
  WiFi.disconnect(false);   // остановить прошлую попытку (точка доступа, если есть, остаётся)
  WiFi.begin(ssid, wifiPassOf(wifiNet));
  wifiTrying = true;
  wifiTryStarted = millis();
  wifiTries++;
}

// попытка закончилась неудачно (сети нет, неверный пароль): пора переходить к следующей
static bool wifiTryFailed(uint32_t now, uint32_t limit)
{
  wl_status_t st = WiFi.status();
  bool failed = (st == WL_NO_SSID_AVAIL || st == WL_CONNECT_FAILED) && now - wifiTryStarted > 3000;
  return failed || now - wifiTryStarted >= limit;
}

static void wifiOnDisconnect(arduino_event_id_t, arduino_event_info_t info)
{
  uint8_t r = info.wifi_sta_disconnected.reason;
  if (r != WIFI_REASON_ASSOC_LEAVE) wifiLastReason = r;   // ASSOC_LEAVE — это сами часы прервали попытку
}

bool initWiFi()
{
  WiFi.mode(WIFI_STA);  // нужен запущенный WiFi, чтобы прочитать сеть из NVS
  WiFi.persistent(true);
  if (!wifiAny()) restoreWiFiFromNVS();
  if (!wifiAny()) {
    Serial.println("SSID not defined");
    return false;
  }
  char HOSTNAME[30];
  wifiHostname(HOSTNAME);
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);   // переподключается wifiService
  // без энергосбережения Wi-Fi: в нём часы просыпаются только к маякам точки доступа (~100 мс), и каждое
  // подтверждение TCP ждёт маяка — передача на сервер управления шла 1,8 КБ за 100 мс. Часы питаются от сети
  WiFi.setSleep(false);
  Serial.println("Подключаемся к WiFi...");
  // обычно сеть есть: дождаться её здесь, до запуска задач (каждую из заданных сетей — до 10 с)
  wifiNet = wifiFirst();
  for (byte k = 0; k < (wifiBoth() ? 2 : 1); k++) {
    wifiTry();
    while (WiFi.status() != WL_CONNECTED && !wifiTryFailed(millis(), 10000)) delay(50);
    if (WiFi.status() == WL_CONNECTED) {
      wifiTrying = false;
      wifiCurNet = wifiNet;
      wifiPrefAt = millis();
      log_add('I', "WiFi: connected to %s (%s network)", wifiSsidOf(wifiNet), wifiNetName(wifiNet));
      Serial.println(WiFi.localIP());
      return true;
    }
    if (wifiBoth()) wifiNet = 1 - wifiNet;
  }
  WiFi.disconnect(false);
  wifiTrying = false;
  wifiNet = wifiFirst();
  Serial.println("Ошибка подключения к WIFI");
  return false;
}

// Из setup(): первое подключение. Без сети часы работают дальше, подключается wifiService
void WiFiConnect_APcreate()
{
  WiFi.onEvent(wifiOnDisconnect, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  mydata.ap_mode = false;
  if (wifiTestMagic == WIFI_TEST_MAGIC) {   // проверка «перезагрузка без сети»
    wifiTestMagic = 0;
    uint32_t s = wifiTestBootS > 10800 ? 10800 : wifiTestBootS;
    wifiTestUntil = wifiNz(millis() + s * 1000UL);
    log_add('W', "WiFi test: no network for %lu s after boot", (unsigned long)s);
  }
  if (initWiFi()) {
    Serial.println("WiFi успешно подключен");
    ap_show_scroll = false;
    return;
  }
  if (!wifiAny()) {
    log_add('W', "WiFi: no network saved");
    wifiApStart(false);
    return;
  }
  wifiDownSince = wifiNz(millis() > 10000UL ? millis() - 10000UL : 1);
  log_add('W', "WiFi: no network found at boot (%s%s%s), retrying (reason %u %s)",
          wifiTestActive() ? WIFI_TEST_SSID : mydata.ssid, wifiBoth() ? ", " : "", wifiBoth() ? mydata.ssid2 : "",
          (unsigned)wifiLastReason, wifiReason(wifiLastReason));
}

// Подключены к неприоритетной сети: изредка искать приоритетную и перейти на неё
static void wifiPreferredCheck(uint32_t now)
{
  byte pref = wifiFirst();
  if (!wifiBoth() || wifiCurNet < 0 || wifiCurNet == pref || wifiTestActive()) {
    if (wifiPrefScan) { WiFi.scanDelete(); wifiPrefScan = false; }
    return;
  }
  if (!wifiPrefScan) {
    if (now - wifiPrefAt < wifiPrefMs) return;
    wifiPrefAt = now;
    // в фоне и только эту сеть, связь не рвёт
    if (WiFi.scanNetworks(true, false, false, 300, 0, wifiSsidOf(pref)) == WIFI_SCAN_RUNNING) wifiPrefScan = true;
    return;
  }
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  // библиотека считает сканирование неудачным через 20 × 300 мс, а при подключённой сети оно идёт дольше
  // (радио возвращается на свой канал); результат всё равно приходит — ждать его до 20 с
  if (n == WIFI_SCAN_FAILED && now - wifiPrefAt < 20000) return;
  wifiPrefScan = false;
  int best = -200;
  for (int i = 0; i < n; i++)
    if (WiFi.SSID(i) == wifiSsidOf(pref) && WiFi.RSSI(i) > best) best = WiFi.RSSI(i);
  WiFi.scanDelete();
  if (best < WIFI_PREF_MIN_RSSI) return;
  log_add('I', "WiFi: preferred network %s is back (%d dBm), switching from %s", wifiSsidOf(pref), best, wifiSsidOf(wifiCurNet));
  wifiSwitching = true;
  wifiNet = pref;
  WiFi.disconnect(false);   // дальше — как при обрыве: сначала приоритетная, не вышло — снова текущая
}

// Состояние подключения: постоянно из loop1
void wifiService()
{
  if (!wifiAny()) return;   // только своя точка доступа
  uint32_t now = millis();
  bool linked = WiFi.status() == WL_CONNECTED;

  if (linked) {
    if (wifiCurNet < 0) wifiCurNet = wifiNet;
    wifiTrying = false;
    if (wifiDownSince) {
      uint32_t s = (now - wifiDownSince) / 1000;
      bool planned = wifiSwitching && s < 60;   // переход на приоритетную сеть
      if (wifiSwitching) {
        // не вышло перейти (вернулись на прежнюю) — искать реже; вышло — снова как обычно
        wifiPrefMs = wifiCurNet == wifiFirst() ? WIFI_PREF_CHECK_MS : min<uint32_t>(wifiPrefMs * 2, WIFI_PREF_CHECK_MAX_MS);
        wifiSwitching = false;
      }
      wifiDownSince = 0;
      wifiPrefAt = now;
      if (!planned) {
        wifiOutages++;
        wifiLastOutageS = s;
      }
      log_add('I', "WiFi: connected to %s (%s network) after %lu min %lu s without network, %lu tries, ip=%s",
              wifiSsidOf(wifiCurNet), wifiNetName(wifiCurNet), (unsigned long)(s / 60), (unsigned long)(s % 60),
              (unsigned long)wifiTries, WiFi.localIP().toString().c_str());
      wifiTries = 0;
      if (mydata.ap_mode) wifiApStop();
      ap_show_scroll = false;
      ntp_request = true;               // SNTP заново (networkTask)
      if (s >= 60) wifiNetBack = true;  // погода, курсы — сразу, не по таймеру
    }
    wifiPreferredCheck(now);
    return;
  }

  if (!wifiDownSince) {   // сеть только что пропала
    wifiDownSince = wifiNz(now);
    wifiTries = 0;
    wifiTrying = false;
    if (wifiPrefScan) { WiFi.scanDelete(); wifiPrefScan = false; }
    if (!wifiSwitching) {
      wifiNet = wifiFirst();   // снова с приоритетной
      log_add('W', "WiFi: connection to %s lost (reason %u %s)", wifiSsidOf(wifiCurNet < 0 ? wifiNet : wifiCurNet),
              (unsigned)wifiLastReason, wifiReason(wifiLastReason));
    }
    wifiCurNet = -1;
    wifiNextTry = now + (wifiSwitching ? 0 : 1000);
  }
  uint32_t down = now - wifiDownSince;

  if (!mydata.ap_mode && down >= WIFI_AP_AFTER_MS) {
    wifiTrying = false;
    wifiApStart(true);
    wifiNextTry = now + 5000;
  }

  if (wifiTrying) {
    if (!wifiTryFailed(now, WIFI_TRY_MS)) return;
    wifiTrying = false;
    WiFi.disconnect(false);
    uint32_t pause;
    if (wifiBoth() && wifiNet == wifiFirst()) {   // приоритетная не нашлась — сразу вторая сеть
      wifiNet = 1 - wifiNet;
      pause = 300;
    } else {                                      // круг закончен — пауза и снова с приоритетной
      wifiNet = wifiFirst();
      pause = down < WIFI_AP_AFTER_MS ? 5000UL : down < 3600000UL ? 30000UL : 60000UL;
      // журнал: не каждый круг — иначе за час перерыва он весь будет из них
      static uint32_t rounds = 0;
      if (wifiTries <= 2) rounds = 0;
      if (rounds++ % 20 == 0)
        log_add('W', "WiFi: still no network for %lu min, %lu tries, last reason %u %s, next in %lu s",
                (unsigned long)(down / 60000), (unsigned long)wifiTries, (unsigned)wifiLastReason,
                wifiReason(wifiLastReason), (unsigned long)(pause / 1000));
    }
    wifiNextTry = now + pause;
    return;
  }
  if ((int32_t)(now - wifiNextTry) < 0) return;
  // к точке доступа подключён телефон (настраивают часы): попытка рвёт связь — не чаще раза в 10 минут
  if (mydata.ap_mode && WiFi.softAPgetStationNum() > 0) {
    static uint32_t lastApTry = 0;
    if (lastApTry && now - lastApTry < WIFI_AP_CLIENT_TRY_MS) return;
    lastApTry = now;
  }
  wifiTry();
}

// Проверка без выключения роутера (web_actions.h, после входа):
// оборвать связь на s секунд — часы ищут несуществующую сеть, как если бы роутер выключили
void wifiTestDrop(uint32_t s)
{
  if (s < 10) s = 10;
  if (s > 10800) s = 10800;
  log_add('W', "WiFi test: dropping network for %lu s", (unsigned long)s);
  wifiTestUntil = wifiNz(millis() + s * 1000UL);
  WiFi.disconnect(false);
}

// перезагрузиться и не находить сеть s секунд; cold — как после отключения питания (время забыть)
void wifiTestBoot(uint32_t s, bool cold)
{
  if (s > 10800) s = 10800;
  wifiTestMagic = WIFI_TEST_MAGIC;
  wifiTestBootS = s;
  log_add('W', "WiFi test: restart without network for %lu s%s", (unsigned long)s, cold ? ", time dropped" : "");
  if (cold) {
    timeKeepForget();
    struct timeval tv = {0, 0};
    settimeofday(&tv, NULL);
  }
  settingsWriteNow();
  delay(200);
  ESP.restart();
}

bool forgetWiFi() {
  mydata.ssid[0] = '\0';
  mydata.pass_v1[0] = '\0';
  mydata.wifi_pass[0] = '\0';
  mydata.ssid2[0] = '\0';
  mydata.wifi_pass2[0] = '\0';
  settingsWriteNow();
  WiFi.disconnect(false, true);  // стереть сеть и из NVS, иначе restoreWiFiFromNVS вернёт её
  return true;
}
