// Сервис управления часами: регистрация на своём сервере и постоянное соединение MQTT по TLS —
// статус «в сети», телеметрия раз в минуту (этап 1), команды и удалённые настройки (этап 2).
// Сервер — папка server/ (README там).
//
// Темы (у часов права только на clock/<id>/#):
//   clock/<id>/status     online / offline (offline публикует брокер, если часы пропали), сохраняемое
//   clock/<id>/telemetry  JSON раз в минуту
//   clock/<id>/settings   JSON настроек из таблицы cloudSettings (без паролей и ключей), сохраняемое —
//                         при подключении и после каждого изменения (с сервера или в веб-интерфейсе часов)
//   clock/<id>/cmd        команды сервера: {"id":"…","cmd":"…","values":{…}}
//   clock/<id>/resp       ответ на команду: {"id":"…","ok":true} или {"id":"…","ok":false,"err":"…"}
//   clock/<id>/log        журнал по команде log: {"id":"…","now":<мс>,"lines":[[<мс>,"I","текст"],…]}
//   clock/<id>/webreq     веб-интерфейс часов через сервер: {"r":"<16 hex>","m":"GET","p":"/путь?запрос",
//                         "c":"cookie","t":"content-type","b":"тело"} — часы выполняют запрос у своего же
//                         веб-сервера (127.0.0.1:80) и отвечают частями в
//   clock/<id>/web        <r 16 байт><номер части 2 байта><флаг: 0 — дальше, 1 — конец, 2 — ошибка><данные>
//                         (данные — сырой HTTP-ответ: строка статуса, заголовки, тело)
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.
//
// Часы сами подключаются к серверу (входящих соединений нет, работает за любым роутером) и доверяют
// только сертификату своего УЦ (cloud_ca.h). Регистрация: POST https://<сервер>:18443/api/v1/register
// {id, secret, model, fw, key} — сервер заводит в брокере учётную запись id / secret с правами только
// на темы clock/<id>/#. Пароль Wi-Fi и ключи сервисов (OWM, narodmon) на сервер не передаются.
// NO_CLOUD (platformio.ini) — сборка без сервиса: для стандартной таблицы разделов (1,25 МБ под прошивку)
// он не помещается. Такие часы сначала переразметить на min_spiffs (вкладка «Инфо»).
#ifndef NO_CLOUD
#include <mqtt_client.h>
#include <esp_mac.h>
#include <Arduino_JSON.h>
#include <lwip/sockets.h>
#include "cloud_ca.h"

void waveDefaults();   // settings_migrate.h

#define CLOUD_API_PORT 18443
#define CLOUD_MQTT_PORT 8883
#define CLOUD_TELEMETRY_MS 60000UL
#define CLOUD_RETRY_MIN_MS 60000UL      // повтор регистрации после ошибки: 1 мин, дальше вдвое дольше
#define CLOUD_RETRY_MAX_MS 900000UL     //   но не реже чем раз в 15 мин

enum { CLOUD_OFF = 0, CLOUD_WAIT_NET, CLOUD_REGISTER, CLOUD_CONNECTING, CLOUD_ONLINE, CLOUD_ERROR };
enum { CLOUD_ERR_NONE = 0, CLOUD_ERR_KEY, CLOUD_ERR_ID, CLOUD_ERR_NET, CLOUD_ERR_HTTP, CLOUD_ERR_MQTT };
volatile byte cloudState = CLOUD_OFF;
volatile byte cloudErr = CLOUD_ERR_NONE;
volatile int cloudErrCode = 0;
volatile bool cloudRestart = false;     // настройки сервиса изменены в веб-интерфейсе
char cloudId[13] = "";                  // MAC без разделителей

static esp_mqtt_client_handle_t cloudMqtt = NULL;
static volatile bool cloudConnected = false;
static volatile bool cloudSendNow = false;
static volatile bool cloudNeedReg = false;   // брокер не пускает (часы удалили на сервере) — зарегистрироваться заново
static bool cloudRegistered = false;
static uint32_t cloudRetryAt = 0, cloudRetryMs = CLOUD_RETRY_MIN_MS, cloudTeleAt = 0;
static char cloudUri[96], cloudTopicStatus[32], cloudTopicTele[32], cloudPass[33];
static char cloudTopicCmd[32], cloudTopicResp[32], cloudTopicSet[32], cloudTopicLog[32];
static uint32_t cloudRebootAt = 0;
static char cloudCmdBuf[1536];
static char cloudWebBuf[2048];
static volatile bool cloudWebPending = false;
static TaskHandle_t cloudWebTask = NULL;
static char cloudTopicWebReq[32], cloudTopicWeb[32];
static volatile bool cloudCmdPending = false;

// ---------- прошивка с сервера ----------
// Панель загружает файл на сервер, сервер проверяет по этому маркеру, что прошивка для этой модели,
// и присылает команду ota с одноразовым кодом файла, размером и MD5. Часы на время скачивания закрывают
// соединение MQTT: двум TLS-сеансам сразу памяти не хватает (net_services.h)
extern const char cloudFwMark[];
const char cloudFwMark[] = "NIXIE_FW_MODEL=" FW_MODEL ";";
static char cloudOtaToken[48] = "";
static char cloudOtaMd5[33] = "";
static uint32_t cloudOtaSize = 0, cloudOtaAt = 0;
static char cloudOtaStatus[72] = "";   // ошибка последней прошивки с сервера — в телеметрию

// ---------- удалённые настройки ----------
// Только то, что можно менять без риска потерять связь: Wi-Fi, пароли, ключи сервисов и адрес сервера
// сюда не входят. Пределы — те же, что в веб-интерфейсе (web_actions.h).
#define CF_NTP 1     // после изменения — применить пояс и синхронизировать время
#define CF_OWM 2     // запросить погоду
struct CloudSetting {
  const char* name;
  void* ptr;
  byte size;         // 1, 2, 4 — число (без знака, кроме 4), 0 — строка
  byte strSize;      // размер буфера строки
  int32_t lo, hi;
  byte fx;
};
#define CSN(f, lo, hi, fx) {#f, &mydata.f, sizeof(mydata.f), 0, lo, hi, fx}
#define CSS(f, fx) {#f, mydata.f, 0, sizeof(mydata.f), 0, 0, fx}
static const CloudSetting cloudSettings[] = {
  CSS(NTPserver, CF_NTP), CSN(tz_idx, 0, TZ_COUNT - 1, CF_NTP),
  CSN(ntp_sync_enable, 0, 1, CF_NTP), CSN(ntp_sync_interval, 10, 1440, CF_NTP),
  CSS(owCity, CF_OWM),
  CSN(lng, 0, 1, 0), CSN(seconds_switch, 0, 1, 0),
  CSN(autoshow_switch, 0, 1, 0), CSN(autoshow_min, 5, 255, 0),
  CSN(anim_change, 0, DIGIT_EFFECTS, 0), CSN(anim_change_sec, 1, 255, 0),
#ifdef NIXIE_PWM
  CSN(anim_mode, 0, BANIM_MODES - 1, 0), CSN(wave_min, 0, BANIM_BASE_MAX, 0), CSN(anim_peak, 10, 100, 0),
  CSN(wave_attack, BANIM_ATTACK_MIN, BANIM_ATTACK_MAX, 0), CSN(wave_decay, BANIM_DECAY_MIN, BANIM_DECAY_MAX, 0),
  CSN(wave_step, BANIM_STEP_MIN, BANIM_STEP_MAX, 0), CSN(anim_power, BANIM_POWER_MIN_X10, BANIM_POWER_MAX_X10, 0),
  CSN(anim_sync, 0, 1, 0), CSN(anim_sensor, 0, 1, 0),
#endif
  CSN(animdots, 0, 12, 0),
#if defined(IV_13) || defined(IV_20) || defined(IN_14)
  CSN(iv13_dots_anim, 0, DOTS_ANIM_COUNT - 1, 0),
#endif
  CSN(offtime_enable, 0, 1, 0), CSN(offtime_start_h, 0, 23, 0), CSN(offtime_start_m, 0, 59, 0),
  CSN(offtime_end_h, 0, 23, 0), CSN(offtime_end_m, 0, 59, 0),
#ifdef CATHODE_CLEAN
  CSN(clean_enable, 0, 1, 0), CSN(clean_hour, 0, 23, 0), CSN(clean_minute, 0, 59, 0), CSN(clean_minutes, 1, 60, 0),
#endif
  CSN(reboot_enable, 0, 1, 0), CSN(reboot_hour, 0, 23, 0), CSN(reboot_minute, 0, 59, 0),
  CSN(buzzer_enable, 0, 1, 0), CSN(buzzer_melody_idx, 0, BUZZER_MELODY_COUNT - 1, 0),
  CSN(buzzer_interval, 5, 60, 0), CSN(buzzer_duration, 50, 2000, 0), CSN(buzzer_volume, 0, 100, 0),
  CSN(ws2812_enable, 0, 1, 0), CSN(ws2812_anim, 0, 19, 0), CSN(ws2812_random_sec, 1, 255, 0),
  CSN(anim_by_mode, 0, 1, 0), CSN(anim_time_mode, 0, 19, 0), CSN(anim_data_mode, 0, 19, 0),
  CSN(veml_enable, 0, 1, 0), CSN(led_manual, 0, 100, 0), CSN(led_hyst, 0, 50, 0),
  CSN(bright_auto, 0, 1, 0), CSN(bright_manual, 0, 100, 0), CSN(bright_hyst, 0, 50, 0),
};
#define CLOUD_SETTINGS_N (sizeof(cloudSettings) / sizeof(cloudSettings[0]))

static int32_t csGet(const CloudSetting& s)
{
  if (s.size == 1) return *(uint8_t*)s.ptr;
  if (s.size == 2) return *(uint16_t*)s.ptr;
  return *(int32_t*)s.ptr;
}

static void csSet(const CloudSetting& s, int32_t v)
{
  if (s.size == 1) *(uint8_t*)s.ptr = (uint8_t)v;
  else if (s.size == 2) *(uint16_t*)s.ptr = (uint16_t)v;
  else *(int32_t*)s.ptr = v;
}

static void jsonAppendStr(String& o, const char* s)
{
  o += '"';
  for (; *s; s++) {
    char c = *s;
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((unsigned char)c < 0x20) { char u[8]; snprintf(u, sizeof(u), "\\u%04x", c); o += u; }
    else o += c;
  }
  o += '"';
}

static bool isHex32(const char* s)
{
  for (byte i = 0; i < 32; i++) if (!isxdigit((unsigned char)s[i])) return false;
  return s[32] == 0;
}

// Пароль этих часов на сервере: создаётся один раз (при работающем Wi-Fi — тогда esp_random даёт
// настоящие случайные числа) и сразу сохраняется
static void cloudEnsureSecret()
{
  if (isHex32(mydata.cloud_secret)) return;
  for (byte i = 0; i < 16; i += 4) {
    uint32_t r = esp_random();
    snprintf(mydata.cloud_secret + i * 2, 9, "%08x", (unsigned)r);
  }
  settingsWriteNow();
  log_add('I', "Cloud: new device secret");
}

// Отключить алгоритм Нейгла на соединении с брокером. Каждая публикация — одна запись TLS, обычно длиннее
// сегмента TCP; без этого хвост записи ждёт подтверждения сервера, и каждая часть ответа веб-интерфейса
// теряет время пинга (≈0,1 с на 1,8 КБ). Клиент MQTT свой сокет не отдаёт — ищем его по порту сервера
static void cloudNoDelay()
{
  int found = 0;
  for (int fd = LWIP_SOCKET_OFFSET; fd < LWIP_SOCKET_OFFSET + CONFIG_LWIP_MAX_SOCKETS; fd++) {
    struct sockaddr_storage a;
    socklen_t l = sizeof(a);
    if (lwip_getpeername(fd, (struct sockaddr*)&a, &l) != 0) continue;
    uint16_t port = a.ss_family == AF_INET ? ntohs(((struct sockaddr_in*)&a)->sin_port)
                  : a.ss_family == AF_INET6 ? ntohs(((struct sockaddr_in6*)&a)->sin6_port) : 0;
    if (port != CLOUD_MQTT_PORT) continue;
    int one = 1;
    if (lwip_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one)) == 0) found++;
  }
  if (!found) log_add('W', "Cloud: broker socket not found (TCP_NODELAY)");
}

static void cloudEvent(void*, esp_event_base_t, int32_t id, void* data)
{
  esp_mqtt_event_handle_t e = (esp_mqtt_event_handle_t)data;
  if (id == MQTT_EVENT_CONNECTED) {
    cloudConnected = true;
    cloudSendNow = true;
    cloudErr = CLOUD_ERR_NONE;
    esp_mqtt_client_publish(e->client, cloudTopicStatus, "online", 6, 1, 1);
    esp_mqtt_client_subscribe(e->client, cloudTopicCmd, 1);
    esp_mqtt_client_subscribe(e->client, cloudTopicWebReq, 1);
    cloudNoDelay();
    cloudSettingsDirty = true;   // сервер получит текущие настройки
    log_add('I', "Cloud: connected");
  } else if (id == MQTT_EVENT_DATA) {
    // запрос к веб-интерфейсу: выполнит задача cloudWebTask, по одному за раз (сервер их выстраивает в очередь)
    if (e->topic_len == (int)strlen(cloudTopicWebReq) && !strncmp(e->topic, cloudTopicWebReq, e->topic_len)) {
      if (e->current_data_offset != 0 || e->data_len != e->total_data_len || e->total_data_len >= (int)sizeof(cloudWebBuf)) return;
      if (cloudWebPending || !cloudWebTask) return;   // сервер не дождётся ответа и сообщит об ошибке
      memcpy(cloudWebBuf, e->data, e->data_len);
      cloudWebBuf[e->data_len] = 0;
      cloudWebPending = true;
      xTaskNotifyGive(cloudWebTask);
      return;
    }
    // команда сервера: выполнит networkTask (cloudService). Целиком, только по одной за раз
    if (e->topic_len != (int)strlen(cloudTopicCmd) || strncmp(e->topic, cloudTopicCmd, e->topic_len)) return;
    if (e->current_data_offset != 0 || e->data_len != e->total_data_len || e->total_data_len >= (int)sizeof(cloudCmdBuf)) {
      if (e->current_data_offset == 0) esp_mqtt_client_publish(e->client, cloudTopicResp, "{\"id\":\"\",\"ok\":false,\"err\":\"too long\"}", 0, 1, 0);
      return;
    }
    if (cloudCmdPending) {
      esp_mqtt_client_publish(e->client, cloudTopicResp, "{\"id\":\"\",\"ok\":false,\"err\":\"busy\"}", 0, 1, 0);
      return;
    }
    memcpy(cloudCmdBuf, e->data, e->data_len);
    cloudCmdBuf[e->data_len] = 0;
    cloudCmdPending = true;
  } else if (id == MQTT_EVENT_DISCONNECTED) {
    if (cloudConnected) log_add('W', "Cloud: disconnected");
    cloudConnected = false;
  } else if (id == MQTT_EVENT_ERROR && e->error_handle) {
    if (e->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
      cloudErr = CLOUD_ERR_MQTT;
      cloudErrCode = e->error_handle->connect_return_code;
      // 4 — неверный логин / пароль, 5 — нет прав: учётной записи на сервере больше нет
      if (cloudErrCode == MQTT_CONNECTION_REFUSE_BAD_USERNAME || cloudErrCode == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED) cloudNeedReg = true;
    } else if (e->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
      cloudErr = CLOUD_ERR_NET;
      cloudErrCode = e->error_handle->esp_tls_last_esp_err;
    }
  }
}

// ---------- веб-интерфейс через сервер ----------
#define CLOUD_WEB_CHUNK 1800
static uint32_t cloudWebPubUs = 0;   // диагностика: время в публикации за текущий запрос
static void cloudWebSend(const char* rid, uint16_t seq, byte flag, const uint8_t* data, size_t n)
{
  uint32_t t = micros();
  static uint8_t pkt[16 + 3 + CLOUD_WEB_CHUNK];
  memcpy(pkt, rid, 16);
  pkt[16] = seq >> 8;
  pkt[17] = seq & 0xFF;
  pkt[18] = flag;
  if (n) memcpy(pkt + 19, data, n);
  if (cloudMqtt) esp_mqtt_client_publish(cloudMqtt, cloudTopicWeb, (const char*)pkt, 19 + n, 0, 0);
  cloudWebPubUs += micros() - t;
}

static void cloudWebRequest()
{
  JSONVar q = JSON.parse(cloudWebBuf);
  cloudWebPending = false;
  if (JSON.typeof(q) != "object" || JSON.typeof(q["r"]) != "string" || strlen((const char*)q["r"]) != 16) return;
  char rid[17];
  strlcpy(rid, (const char*)q["r"], sizeof(rid));
  auto str = [&](const char* k) -> String { return JSON.typeof(q[k]) == "string" ? String((const char*)q[k]) : String(); };
  String m = str("m"), p = str("p"), ck = str("c"), ct = str("t"), body = str("b");
  bool ok = (m == "GET" || m == "POST") && p.startsWith("/");
  for (size_t i = 0; ok && i < p.length(); i++) if ((unsigned char)p[i] <= ' ') ok = false;   // без пробелов и переводов строк
  for (size_t i = 0; ok && i < ck.length(); i++) if ((unsigned char)ck[i] < ' ') ok = false;
  for (size_t i = 0; ok && i < ct.length(); i++) if ((unsigned char)ct[i] < ' ') ok = false;
  if (!ok) { cloudWebSend(rid, 0, 2, (const uint8_t*)"bad request", 11); return; }
  WiFiClient cl;
  if (!cl.connect(IPAddress(127, 0, 0, 1), 80, 3000)) { cloudWebSend(rid, 0, 2, (const uint8_t*)"connect failed", 14); return; }
  // HTTP/1.0: веб-сервер отвечает без chunked и закрывает соединение в конце ответа
  String h = m + " " + p + " HTTP/1.0\r\nHost: clock\r\nConnection: close\r\n";
  if (ck.length()) h += "Cookie: " + ck + "\r\n";
  if (m == "POST") {
    if (ct.length()) h += "Content-Type: " + ct + "\r\n";
    h += "Content-Length: " + String(body.length()) + "\r\n";
  }
  h += "\r\n";
  cl.print(h);
  if (body.length()) cl.print(body);
  static uint8_t buf[CLOUD_WEB_CHUNK];
  uint16_t seq = 0;
  size_t n = 0, total = 0;
  cloudWebPubUs = 0;
  uint32_t tStart = millis(), tFirst = 0;
  uint32_t t0 = millis(), last = millis();
  while (millis() - t0 < 15000 && millis() - last < 5000) {
    int a = cl.available();
    if (a > 0) {
      int r = cl.read(buf + n, min((int)(CLOUD_WEB_CHUNK - n), a));
      if (r > 0) { n += r; total += r; last = millis(); if (!tFirst) tFirst = last; }
      if (n == CLOUD_WEB_CHUNK) { cloudWebSend(rid, seq++, 0, buf, n); n = 0; }
    } else if (!cl.connected()) break;
    else delay(2);
  }
  bool done = !cl.connected() && !cl.available();
  cl.stop();
  // отладка (уровень D — только в Serial, пока на вкладке «Лог» не включено «Подробно»)
  if (total > 4000)
    log_add('D', "Cloud web %.24s: %u B, first byte %lu ms, total %lu ms, publish %lu ms, parts %u", p.c_str(), (unsigned)total,
            (unsigned long)(tFirst ? tFirst - tStart : 0), (unsigned long)(millis() - tStart), (unsigned long)(cloudWebPubUs / 1000), seq + 1);
  if (done) cloudWebSend(rid, seq, 1, buf, n);
  else {
    if (n) cloudWebSend(rid, seq++, 0, buf, n);
    cloudWebSend(rid, seq, 2, (const uint8_t*)"timeout", 7);
  }
}

static void cloudWebLoop(void*)
{
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (cloudWebPending) cloudWebRequest();
  }
}

static void cloudStop()
{
  if (cloudMqtt) {
    esp_mqtt_client_stop(cloudMqtt);
    esp_mqtt_client_destroy(cloudMqtt);
    cloudMqtt = NULL;
  }
  cloudConnected = false;
}

static void cloudStart()
{
  snprintf(cloudUri, sizeof(cloudUri), "mqtts://%s:%d", mydata.cloud_host, CLOUD_MQTT_PORT);
  snprintf(cloudTopicStatus, sizeof(cloudTopicStatus), "clock/%s/status", cloudId);
  snprintf(cloudTopicTele, sizeof(cloudTopicTele), "clock/%s/telemetry", cloudId);
  snprintf(cloudTopicCmd, sizeof(cloudTopicCmd), "clock/%s/cmd", cloudId);
  snprintf(cloudTopicResp, sizeof(cloudTopicResp), "clock/%s/resp", cloudId);
  snprintf(cloudTopicSet, sizeof(cloudTopicSet), "clock/%s/settings", cloudId);
  snprintf(cloudTopicLog, sizeof(cloudTopicLog), "clock/%s/log", cloudId);
  snprintf(cloudTopicWebReq, sizeof(cloudTopicWebReq), "clock/%s/webreq", cloudId);
  snprintf(cloudTopicWeb, sizeof(cloudTopicWeb), "clock/%s/web", cloudId);
  if (!cloudWebTask) xTaskCreatePinnedToCore(cloudWebLoop, "cloudweb", 6144, NULL, 1, &cloudWebTask, 0);
  strlcpy(cloudPass, mydata.cloud_secret, sizeof(cloudPass));
  esp_mqtt_client_config_t cfg = {};
  cfg.uri = cloudUri;
  cfg.client_id = cloudId;
  cfg.username = cloudId;
  cfg.password = cloudPass;
  cfg.cert_pem = CLOUD_CA_PEM;
  cfg.lwt_topic = cloudTopicStatus;   // часы пропали — брокер сам опубликует offline
  cfg.lwt_msg = "offline";
  cfg.lwt_msg_len = 7;
  cfg.lwt_qos = 1;
  cfg.lwt_retain = 1;
  cfg.keepalive = 60;
  cfg.reconnect_timeout_ms = 15000;
  cfg.network_timeout_ms = 15000;
  // приоритет ниже задачи ШИМ ламп (5) и наравне с loop1: ядро задаче MQTT в этой сборке не назначить
  cfg.task_prio = 1;
  cfg.task_stack = 6144;
  cfg.buffer_size = 2048;       // входящие команды; исходящее большее (журнал) клиент шлёт частями
  cfg.out_buffer_size = 2048;
  cloudMqtt = esp_mqtt_client_init(&cfg);
  if (!cloudMqtt) return;
  esp_mqtt_client_register_event(cloudMqtt, MQTT_EVENT_ANY, cloudEvent, NULL);
  esp_mqtt_client_start(cloudMqtt);
}

// Регистрация (повторная — тем же паролем — безопасна). Код HTTP или < 0 — ошибка соединения
static int cloudRegister()
{
  WiFiClientSecure tls;
  tls.setCACert(CLOUD_CA_PEM);
  tls.setTimeout(15);
  HTTPClient http;
  char url[112];
  snprintf(url, sizeof(url), "https://%s:%d/api/v1/register", mydata.cloud_host, CLOUD_API_PORT);
  if (!http.begin(tls, url)) return -1;
  http.setTimeout(15000);
  http.addHeader("Content-Type", "application/json");
  char body[224];
  int n = snprintf(body, sizeof(body), "{\"id\":\"%s\",\"secret\":\"%s\",\"model\":\"%s\",\"fw\":\"%s\",\"key\":\"%s\"}",
                   cloudId, mydata.cloud_secret, FW_MODEL, FW_VERSION, mydata.cloud_key);
  int code = http.POST((uint8_t*)body, n);
  http.end();
  return code;
}

static void cloudTelemetry()
{
  char b[460];
  int n = snprintf(b, sizeof(b),
    "{\"fw\":\"%s\",\"model\":\"%s\",\"up\":%lu,\"rssi\":%d,\"heap\":%u,\"heap_min\":%u,"
    "\"ip\":\"%s\",\"lux\":%d,\"synced\":%d,\"eff\":%d,\"anim\":%d,\"wn\":%lu,\"wl\":%lu,\"wr\":%u,\"ota\":\"%s\"}",
    FW_VERSION, FW_MODEL, (unsigned long)(esp_timer_get_time() / 1000000ULL), (int)WiFi.RSSI(),
    (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(), WiFi.localIP().toString().c_str(),
    veml_ok ? (int)vemllux : -1, time_synced ? 1 : 0, (int)mydata.anim_change, (int)mydata.anim_mode,
    (unsigned long)wifiOutages, (unsigned long)wifiLastOutageS, (unsigned)wifiLastReason,   // обрывы Wi-Fi (wifi_conn.h)
    cloudOtaStatus);
  if (n > 0 && n < (int)sizeof(b)) esp_mqtt_client_publish(cloudMqtt, cloudTopicTele, b, n, 0, 0);
}

static void cloudPublishSettings()
{
  String o;
  o.reserve(1600);
  o = "{\"model\":\"" FW_MODEL "\"";
  for (size_t i = 0; i < CLOUD_SETTINGS_N; i++) {
    const CloudSetting& s = cloudSettings[i];
    o += ",\"";
    o += s.name;
    o += "\":";
    if (s.size) o += csGet(s);
    else jsonAppendStr(o, (const char*)s.ptr);
  }
  o += '}';
  esp_mqtt_client_publish(cloudMqtt, cloudTopicSet, o.c_str(), o.length(), 1, 1);
}

static void cloudReply(const char* reqId, const char* err, int applied = -1)
{
  String o = "{\"id\":";
  jsonAppendStr(o, reqId);
  o += err ? ",\"ok\":false,\"err\":" : ",\"ok\":true";
  if (err) jsonAppendStr(o, err);
  if (applied >= 0) { o += ",\"applied\":"; o += applied; }
  o += '}';
  esp_mqtt_client_publish(cloudMqtt, cloudTopicResp, o.c_str(), o.length(), 1, 0);
}

// set: сначала проверить все значения, применить — только если всё верно
static void cloudCmdSet(const char* reqId, JSONVar& vals)
{
  static char err[96];
  if (JSON.typeof(vals) != "object") { cloudReply(reqId, "values must be an object"); return; }
  JSONVar keys = vals.keys();
  int n = keys.length();
  for (int k = 0; k < n; k++) {
    const char* key = (const char*)keys[k];
    const CloudSetting* s = NULL;
    for (size_t i = 0; i < CLOUD_SETTINGS_N; i++) if (!strcmp(cloudSettings[i].name, key)) { s = &cloudSettings[i]; break; }
    if (!s) { snprintf(err, sizeof(err), "unknown setting %s", key); cloudReply(reqId, err); return; }
    JSONVar v = vals[key];
    String t = JSON.typeof(v);
    if (s->size) {
      double d = t == "boolean" ? ((bool)v ? 1 : 0) : t == "number" ? (double)v : NAN;
      if (isnan(d) || d != (double)(int32_t)d || d < s->lo || d > s->hi) {
        snprintf(err, sizeof(err), "%s: integer %ld..%ld expected", key, (long)s->lo, (long)s->hi);
        cloudReply(reqId, err);
        return;
      }
    } else {
      const char* str = t == "string" ? (const char*)v : NULL;
      bool ok = str && strlen(str) < s->strSize;
      for (const char* p = str; ok && *p; p++) if ((unsigned char)*p < 0x20) ok = false;
      if (ok && (s->fx & CF_NTP)) for (const char* p = str; *p; p++) if (!isalnum((unsigned char)*p) && *p != '.' && *p != '-') ok = false;
      if (!ok) { snprintf(err, sizeof(err), "%s: string up to %d chars expected", key, s->strSize - 1); cloudReply(reqId, err); return; }
    }
  }
  byte fx = 0;
  for (int k = 0; k < n; k++) {
    const char* key = (const char*)keys[k];
    for (size_t i = 0; i < CLOUD_SETTINGS_N; i++) {
      const CloudSetting& s = cloudSettings[i];
      if (strcmp(s.name, key)) continue;
      JSONVar v = vals[key];
      if (s.size) csSet(s, JSON.typeof(v) == "boolean" ? ((bool)v ? 1 : 0) : (int32_t)(double)v);
      else strlcpy((char*)s.ptr, (const char*)v, s.strSize);
      fx |= s.fx;
    }
  }
#ifdef NIXIE_PWM
  if (mydata.anim_peak < mydata.wave_min) mydata.anim_peak = mydata.wave_min;
#endif
  if (fx & CF_NTP) ntp_request = true;
  if (fx & CF_OWM) owm_request = true;
  settingsChanged();
  log_add('I', "Cloud: %d settings changed", n);
  cloudReply(reqId, NULL, n);
}

static void cloudSendLog(const char* reqId)
{
  String o;
  o.reserve(LOG_ENTRIES * (LOG_LINE_LEN + 24) + 64);
  o = "{\"id\":";
  jsonAppendStr(o, reqId);
  o += ",\"now\":";
  o += millis();
  o += ",\"lines\":[";
  LogEntry e;
  for (byte i = 0; ; i++) {
    portENTER_CRITICAL(&logMux);
    bool have = i < log_count;
    if (have) e = log_entries[(log_write_idx + LOG_ENTRIES - log_count + i) % LOG_ENTRIES];
    portEXIT_CRITICAL(&logMux);
    if (!have) break;
    if (i) o += ',';
    o += '[';
    o += e.time;
    o += ",\"";
    o += e.level;
    o += "\",";
    // имя сети Wi-Fi на сервер не отправлять
    const char* hit = mydata.ssid[0] ? strstr(e.msg, mydata.ssid) : NULL;
    if (hit) {
      char masked[LOG_LINE_LEN + 8];
      snprintf(masked, sizeof(masked), "%.*s***%s", (int)(hit - e.msg), e.msg, hit + strlen(mydata.ssid));
      jsonAppendStr(o, masked);
    } else jsonAppendStr(o, e.msg);
    o += ']';
  }
  o += "]}";
  esp_mqtt_client_publish(cloudMqtt, cloudTopicLog, o.c_str(), o.length(), 1, 0);
}

static bool cloudTokenOk(const char* s)
{
  size_t n = strlen(s);
  if (n < 16 || n >= sizeof(cloudOtaToken)) return false;
  for (; *s; s++) if (!isalnum((unsigned char)*s) && *s != '-' && *s != '_') return false;
  return true;
}

static void cloudCmdOta(const char* reqId, JSONVar& m)
{
  if (!m.hasOwnProperty("values")) { cloudReply(reqId, "values required"); return; }
  JSONVar v = m["values"];
  if (JSON.typeof(v) != "object" || !v.hasOwnProperty("token") || !v.hasOwnProperty("size") || !v.hasOwnProperty("md5") ||
      JSON.typeof(v["token"]) != "string" || JSON.typeof(v["size"]) != "number" || JSON.typeof(v["md5"]) != "string") {
    cloudReply(reqId, "bad ota values");
    return;
  }
  const char* tok = (const char*)v["token"];
  const char* md5 = (const char*)v["md5"];
  double size = (double)v["size"];
  const esp_partition_t* part = esp_ota_get_next_update_partition(NULL);
  bool md5ok = strlen(md5) == 32;
  for (const char* p = md5; *p && md5ok; p++) md5ok = isxdigit((unsigned char)*p);
  if (!cloudTokenOk(tok) || !md5ok) { cloudReply(reqId, "bad ota values"); return; }
  if (!part || size < 65536 || size > part->size) { cloudReply(reqId, "firmware does not fit"); return; }
  if (cloudOtaAt) { cloudReply(reqId, "busy"); return; }
  strlcpy(cloudOtaToken, tok, sizeof(cloudOtaToken));
  strlcpy(cloudOtaMd5, md5, sizeof(cloudOtaMd5));
  cloudOtaSize = (uint32_t)size;
  cloudOtaStatus[0] = 0;
  cloudOtaAt = millis() | 1;   // скачивание — из cloudService, когда ответ уйдёт
  cloudReply(reqId, NULL);
}

// Скачать прошивку с сервера и записать (networkTask). Успех — перезагрузка, ошибка — снова MQTT
static void cloudOtaRun()
{
  cloudOtaAt = 0;
  log_add('I', "Cloud OTA: downloading %lu bytes (%s)", (unsigned long)cloudOtaSize, cloudFwMark);
  if (settingsDirty) settingsWriteNow();
  esp_mqtt_client_publish(cloudMqtt, cloudTopicStatus, "offline", 7, 1, 1);
  delay(300);
  cloudStop();   // освободить память TLS-сеанса MQTT
  delay(200);
  char url[160];
  snprintf(url, sizeof(url), "https://%s:%d/api/v1/fw/%s", mydata.cloud_host, CLOUD_API_PORT, cloudOtaToken);
  const char* err = NULL;
  static char errBuf[48];
  WiFiClientSecure tls;
  tls.setCACert(CLOUD_CA_PEM);
  tls.setTimeout(15);
  HTTPClient http;
  http.setTimeout(15000);
  http.begin(tls, url);
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    snprintf(errBuf, sizeof(errBuf), "download HTTP %d", code);
    err = errBuf;
  } else if (http.getSize() != (int)cloudOtaSize) {
    err = "size mismatch";
  } else if (!Update.begin(cloudOtaSize, U_FLASH)) {
    err = Update.errorString();
  } else {
    Update.setMD5(cloudOtaMd5);   // Update.end проверит
    WiFiClient* s = http.getStreamPtr();
    uint8_t* buf = (uint8_t*)malloc(4096);
    uint32_t done = 0, last = millis();
    byte step = 0;
    if (!buf) err = "no memory";
    // читать с ожиданием (readBytes ждёт до тайм-аута клиента), не по available()/connected(): сервер отдаёт
    // файл и закрывает соединение, а хвост ещё лежит в буферах — connected() уже false, available() между
    // записями TLS — 0, и скачивание обрывалось на ~80 %
    while (!err && done < cloudOtaSize && millis() - last < 20000) {
      size_t want = min<size_t>(4096, cloudOtaSize - done);
      int n = s->readBytes(buf, want);
      if (n <= 0) continue;
      if (Update.write(buf, n) != (size_t)n) { err = Update.errorString(); break; }
      done += n;
      last = millis();
      byte pct = (uint64_t)done * 100 / cloudOtaSize;
      if (pct >= (step + 1) * 25 && pct < 100) { step = pct / 25; log_add('I', "Cloud OTA: %u%%", (unsigned)pct); }
    }
    free(buf);
    if (!err && done != cloudOtaSize) err = "download interrupted";
    if (!err && !Update.end()) err = Update.errorString();   // в том числе неверный MD5
    if (err) Update.abort();
  }
  http.end();
  if (!err) {
    log_add('I', "Cloud OTA: done, restarting");
    delay(300);
    ESP.restart();
  }
  snprintf(cloudOtaStatus, sizeof(cloudOtaStatus), "error: %s", err);
  for (char* p = cloudOtaStatus; *p; p++) if (*p == '"' || *p == '\\' || (unsigned char)*p < 32) *p = ' ';
  log_add('W', "Cloud OTA: %s", cloudOtaStatus);
  cloudSendNow = true;   // MQTT поднимет cloudService (cloudMqtt = NULL), телеметрия сообщит об ошибке
}

static void cloudRunCommand()
{
  JSONVar m = JSON.parse(cloudCmdBuf);
  cloudCmdPending = false;
  if (JSON.typeof(m) != "object" || JSON.typeof(m["cmd"]) != "string") { cloudReply("", "bad command"); return; }
  char reqId[40] = "";
  if (JSON.typeof(m["id"]) == "string") strlcpy(reqId, (const char*)m["id"], sizeof(reqId));
  String cmd = (const char*)m["cmd"];
  if (cmd != "get" && cmd != "log") log_add('I', "Cloud: command %s", cmd.c_str());
  if (cmd == "get") { cloudPublishSettings(); cloudReply(reqId, NULL); }
  else if (cmd == "set") {
    JSONVar vals = m["values"];
    cloudCmdSet(reqId, vals);
    cloudSettingsDirty = true;
  }
  else if (cmd == "log") { cloudSendLog(reqId); cloudReply(reqId, NULL); }
  else if (cmd == "reboot") { cloudReply(reqId, NULL); cloudRebootAt = millis() | 1; }
  else if (cmd == "ntp") { ntp_request = true; cloudReply(reqId, NULL); }
  else if (cmd == "weather") { owm_request = true; cloudReply(reqId, NULL); }
  else if (cmd == "ota") cloudCmdOta(reqId, m);
#ifdef CATHODE_CLEAN
  else if (cmd == "clean") { clean_cmd = 1; cloudReply(reqId, NULL); }
  else if (cmd == "clean_stop") { clean_cmd = 2; cloudReply(reqId, NULL); }
#endif
#ifdef NIXIE_PWM
  else if (cmd == "anim_defaults") { waveDefaults(); settingsChanged(); cloudReply(reqId, NULL); }
#endif
  else cloudReply(reqId, "unknown command");
}

// Каждую секунду из networkTask. online — сеть работает
void cloudService(bool online)
{
  if (!cloudId[0]) {
    uint8_t m[6];
    esp_efuse_mac_get_default(m);
    snprintf(cloudId, sizeof(cloudId), "%02x%02x%02x%02x%02x%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
  }
  if (cloudRestart) {   // изменили адрес, ключ или включили / выключили
    cloudRestart = false;
    cloudStop();
    cloudRegistered = false;
    cloudRetryAt = 0;
    cloudRetryMs = CLOUD_RETRY_MIN_MS;
    cloudErr = CLOUD_ERR_NONE;
  }
  if (!mydata.cloud_enable || !mydata.cloud_host[0]) {
    if (cloudMqtt) cloudStop();
    cloudState = CLOUD_OFF;
    return;
  }
  // TLS проверяет срок сертификата — нужно настоящее время; дальше переподключается сам клиент MQTT
  if (!cloudMqtt && (!online || !time_synced)) {
    cloudState = CLOUD_WAIT_NET;
    return;
  }
  if (cloudNeedReg) {
    cloudNeedReg = false;
    cloudStop();
    cloudRegistered = false;
    log_add('W', "Cloud: broker refused (code %d), registering again", cloudErrCode);
  }
  if (!cloudRegistered) {
    if (cloudRetryAt && (int32_t)(millis() - cloudRetryAt) < 0) return;   // ждём повтора (cloudState = ERROR)
    cloudState = CLOUD_REGISTER;
    cloudEnsureSecret();
    int code = cloudRegister();
    if (code == 200) {
      cloudRegistered = true;
      cloudRetryAt = 0;
      cloudRetryMs = CLOUD_RETRY_MIN_MS;
      log_add('I', "Cloud: registered on %s, id %s", mydata.cloud_host, cloudId);
    } else {
      cloudErr = code == 403 ? CLOUD_ERR_KEY : code == 409 ? CLOUD_ERR_ID : code < 0 ? CLOUD_ERR_NET : CLOUD_ERR_HTTP;
      cloudErrCode = code;
      cloudState = CLOUD_ERROR;
      cloudRetryAt = millis() + cloudRetryMs;
      log_add('W', "Cloud: register failed (%d), retry in %lu s", code, (unsigned long)(cloudRetryMs / 1000));
      cloudRetryMs = min<uint32_t>(cloudRetryMs * 2, CLOUD_RETRY_MAX_MS);
      return;
    }
  }
  if (!cloudMqtt) cloudStart();
  cloudState = cloudConnected ? CLOUD_ONLINE : (cloudErr != CLOUD_ERR_NONE ? CLOUD_ERROR : CLOUD_CONNECTING);
  if (cloudRebootAt && millis() - cloudRebootAt > 1500) {   // ответ на команду успел уйти
    if (settingsDirty) settingsWriteNow();
    log_add('W', "Cloud: reboot by server");
    esp_mqtt_client_publish(cloudMqtt, cloudTopicStatus, "offline", 7, 1, 1);   // не ждать, пока брокер заметит
    delay(500);
    ESP.restart();
  }
  if (cloudConnected && cloudCmdPending) cloudRunCommand();
  if (cloudOtaAt && millis() - cloudOtaAt > 1000) { cloudOtaRun(); return; }
  if (cloudConnected && cloudSettingsDirty && millis() - settingsDirtyAt > 1000) {
    cloudSettingsDirty = false;
    cloudPublishSettings();
  }
  if (cloudConnected && (cloudSendNow || millis() - cloudTeleAt >= CLOUD_TELEMETRY_MS)) {
    cloudSendNow = false;
    cloudTeleAt = millis();
    cloudTelemetry();
  }
}

// Оставить в строке только латинские буквы, цифры и символы extra (пробелы по краям — тоже прочь)
void cloudFilter(char* s, const char* extra)
{
  char* d = s;
  for (char* p = s; *p; p++)
    if (isalnum((unsigned char)*p) || strchr(extra, *p)) *d++ = *p;
  *d = 0;
}

// Строка состояния для веб-интерфейса
String cloudStatusText()
{
  byte l = mydata.lng ? 1 : 0;
  String s = CLOUD_STATE_NAMES[l][cloudState < 6 ? cloudState : 0];
  if (cloudState == CLOUD_ERROR && cloudErr < 6) {
    s += ": ";
    s += CLOUD_ERR_NAMES[l][cloudErr];
    if (cloudErr == CLOUD_ERR_HTTP || cloudErr == CLOUD_ERR_MQTT || cloudErr == CLOUD_ERR_NET) { s += " ("; s += cloudErrCode; s += ")"; }
  }
  return s;
}
#else
volatile bool cloudRestart = false;
char cloudId[13] = "";
void cloudService(bool) {}
void cloudFilter(char*, const char*) {}
String cloudStatusText() { return String(); }
#endif
