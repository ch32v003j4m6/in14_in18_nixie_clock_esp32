// Интернет-сервисы: HTTP-запросы, курсы (CoinGecko, ЦБ), narodmon.ru, OpenWeatherMap
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

// MD5 ключа narodmon (uuid запроса) — 32 hex-символа в нижнем регистре (MD5Builder из ядра ESP32)
void md5(char * apimd5) {
  MD5Builder b;
  b.begin();
  b.add(apimd5);
  b.calculate();
  b.getChars(mydata.NarodmoonApiMD5);   // 33 байта с нулём, поле — 40
}

// Адреса http:// — без TLS: TLS-сеансу нужно ~40 КБ памяти, а постоянное соединение с сервером управления
// (cloud.h) держит своё такое же — второму памяти часто не хватает (ошибки выделения памяти mbedTLS, HTTP -1).
// Погода и курс ЦБ доступны и по http, по https — только CoinGecko
String httpGETRequest(const char * serverName) {
  bool tls = !strncmp(serverName, "https:", 6);
  WiFiClientSecure sclient;
  WiFiClient pclient;
  if (tls) {
    sclient.setInsecure();
    sclient.setTimeout(5);            // у WiFiClientSecure — в секундах
    sclient.setHandshakeTimeout(8);   // по умолчанию 120 с
  } else {
    pclient.setTimeout(5);
  }
  HTTPClient http;
  if (tls) http.begin(sclient, serverName);
  else http.begin(pclient, serverName);
  http.setTimeout(3000);
  unsigned long t = millis();
  int httpResponseCode = http.GET();
  String payload = "{}";
  if (httpResponseCode == HTTP_CODE_OK) {
    payload = http.getString();
  } else {
    // ключ OpenWeatherMap в журнал не писать
    String shown = serverName;
    int k = shown.indexOf("APPID=");
    if (k >= 0) { int e = shown.indexOf('&', k); shown = shown.substring(0, k + 6) + "***" + (e > 0 ? shown.substring(e) : String()); }
    // причина: ошибка TLS (mbedTLS) и самый большой свободный блок памяти — TLS-сеансу нужно ~40 КБ подряд
    char err[48] = "";
    int ec = tls ? sclient.lastError(err, sizeof(err)) : 0;
    log_add('W', "HTTP %d -> %s (tls %d %s, heap %u, block %u)", httpResponseCode, shown.c_str(), ec, err,
            (unsigned)ESP.getFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  }
  http.end();
  log_add('D', "HTTP %dms %s", millis() - t, serverName);
  return payload;
}

// Число obj[a][b], если оно есть. Проверять "number" и наличие ключа обязательно: обращение к отсутствующему
// ключу в Arduino_JSON создаёт его со значением null, а null в числе — мусор (2147483647, 0)
static bool jsonNum(JSONVar& obj, const char* a, const char* b, double& out)
{
  if (JSON.typeof(obj) != "object" || !obj.hasOwnProperty(a)) return false;
  JSONVar o = obj[a];
  if (JSON.typeof(o) != "object" || !o.hasOwnProperty(b)) return false;
  JSONVar n = o[b];
  if (JSON.typeof(n) != "number") return false;
  out = (double)n;
  return true;
}

// true — получен хотя бы один курс
bool updateCryptoRates()
{
  if (WiFi.status() != WL_CONNECTED) return false;
  bool got = false;

  unsigned long deadline = millis() + 6000;
  String payload;

  payload = httpGETRequest("https://api.coingecko.com/api/v3/simple/price?ids=bitcoin,ethereum&vs_currencies=usd");
  JSONVar json = JSON.parse(payload);
  double v;
  // только настоящие числа: пустой ответ ("{}" при ошибке) прежние курсы не трогает (см. jsonNum)
  if (jsonNum(json, "bitcoin", "usd", v) && v > 0) { pricebtc = (int)(v + 0.5); got = true; }
  if (jsonNum(json, "ethereum", "usd", v) && v > 0) { priceeth = (int)(v + 0.5); got = true; }

  if (millis() < deadline) {
    payload = httpGETRequest("http://www.cbr-xml-daily.ru/daily_json.js");
    json = JSON.parse(payload);
    if (JSON.typeof(json) == "object" && json.hasOwnProperty("Valute")) {
      JSONVar val = json["Valute"];
      if (jsonNum(val, "USD", "Value", v) && v > 0 && v < 100000) { usdRubRate = (int)(v + 0.5); got = true; }
    }
  }

  if (got) log_add('I', "Rates update BTC=%d ETH=%d USD/RUB=%d", pricebtc, priceeth, usdRubRate);
  else log_add('W', "Rates update failed, retry in 1 min");
  return got;
}

#define NARODMON_UPDATE_INTERVAL 300000UL
#define NARODMON_RETRY_INTERVAL 30000UL
static timerMinim narodmonTimer(NARODMON_UPDATE_INTERVAL);
int nrd_values[NAROD_MAX];        // округлённые значения для индикаторов (индекс = порядок в narod_sensors)
byte nrd_kind[NAROD_MAX];         // вид датчика NK_* (для значков °C / %)

// Убираем символы, ломающие список GP.SELECT (запятая) и HTML-разметку страницы
void cleanName(char* s) {
  for (; *s; s++) if (*s == ',' || *s == '<' || *s == '>' || *s == '"' || *s == '\'' || *s == '&') *s = ' ';
}

// Вид датчика narodmon: по коду type из API (1 — t, 2 — RH, 3 — давление),
// при неизвестном коде — по единице измерения
byte narodKind(byte type, const char* unit) {
  if (type == 1) return NK_TEMP;
  if (type == 2) return NK_HUM;
  if (type == 3) return NK_PRESS;
  if (!strcmp(unit, "°") || !strcmp(unit, "°C")) return NK_TEMP;
  if (!strcmp(unit, "%")) return NK_HUM;
  if (strstr(unit, "mmHg") || strstr(unit, "hPa") || strstr(unit, "мм") || strstr(unit, "гПа")) return NK_PRESS;
  if (!strcmp(unit, "dBm")) return NK_SIGNAL;
  return NK_OTHER;
}

// Значение для веб-интерфейса: "-14.1°", "748.6 mmHg"
String narodWebValue(const NarodSensor& s) {
  String out = String(s.value, 1);
  if (strcmp(s.unit, "°") && strcmp(s.unit, "%")) out += ' ';
  out += s.unit;
  return out;
}

void narodSetStatus(const char* msg) {
  if (srcMutex) xSemaphoreTake(srcMutex, portMAX_DELAY);
  strlcpy(narod_status, msg, sizeof(narod_status));
  cleanName(narod_status);   // текст ошибки приходит с сервера и выводится на страницу
  if (srcMutex) xSemaphoreGive(srcMutex);
}

// Кодирование параметра URL (город с пробелом или кириллицей)
String urlEncode(const char* s) {
  static const char hex[] = "0123456789ABCDEF";
  String out;
  for (; *s; s++) {
    uint8_t c = (uint8_t)*s;
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
    else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}

void narodmonRetryLater(const char* msg) {
  narodSetStatus(msg);
  narodmonTimer.setInterval(NARODMON_RETRY_INTERVAL);
  narodmonTimer.reset();
}

// Опрос прибора narodmon.ru: все датчики прибора находятся автоматически (до NAROD_MAX),
// вид определяется по коду type / единице, порядок — по id датчика (не меняется между запросами).
// force — опросить сразу (кнопка «Обновить», смена ключа или ID)
void narodmonUpdate(bool force)
{
  if (WiFi.status() != WL_CONNECTED) return;
  static bool firstRun = true;
  if (!force && !firstRun && !narodmonTimer.isReady()) return;
  firstRun = false;
  if (strlen(mydata.NarodmoonID) == 0 || strlen(mydata.NarodmoonApi) == 0) return;

  md5(mydata.NarodmoonApi);

  String body = "{\"cmd\":\"sensorsOnDevice\",\"devices\":[";
  body += mydata.NarodmoonID;
  body += "],\"uuid\":\"";
  body += mydata.NarodmoonApiMD5;
  body += "\",\"lang\":\"ru\"}";

  WiFiClient client;
  HTTPClient http;
  http.begin(client, "http://api.narodmon.ru");
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Narodmon-Api-Key", mydata.NarodmoonApi);
  http.addHeader("User-Agent", "NixieClock");
  http.setConnectTimeout(5000);
  http.setTimeout(5000);

  unsigned long t = millis();
  int httpCode = http.POST(body);
  String payload;
  if (httpCode == HTTP_CODE_OK) {
    payload = http.getString();
  } else {
    log_add('W', "Narodmon HTTP %d", httpCode);
    http.end();
    char msg[40];
    snprintf(msg, sizeof(msg), "HTTP error %d", httpCode);
    narodmonRetryLater(msg);
    return;
  }
  http.end();
  log_add('D', "Narodmon %dms", millis() - t);

  JSONVar json = JSON.parse(payload);
  if (JSON.typeof(json) == "undefined") {
    log_add('W', "Narodmon JSON parse failed, raw: %.80s", payload.c_str());
    narodmonRetryLater("Bad response");
    return;
  }
  if (JSON.typeof(json["error"]) == "string") {            // неверный ключ, нет доступа к прибору и т.п.
    char msg[64];
    snprintf(msg, sizeof(msg), "%s", (const char*)json["error"]);
    log_add('W', "Narodmon error: %s", msg);
    narodmonRetryLater(msg);
    return;
  }
  if (JSON.typeof(json["devices"]) == "undefined" || json["devices"].length() == 0) {
    log_add('W', "Narodmon no devices in response");
    narodmonRetryLater("Device not found");
    return;
  }

  JSONVar dev = json["devices"][0];
  JSONVar sensors = dev["sensors"];
  if (JSON.typeof(sensors) == "undefined") {
    log_add('W', "Narodmon no sensors in device");
    narodmonRetryLater("No sensors");
    return;
  }

  NarodSensor tmp[NAROD_MAX];
  byte n = 0;
  for (int i = 0; i < sensors.length() && n < NAROD_MAX; i++) {
    JSONVar s = sensors[i];
    if (JSON.typeof(s) == "undefined" || JSON.typeof(s["value"]) != "number") continue;  // датчик без значения
    NarodSensor& d = tmp[n];
    memset(&d, 0, sizeof(d));
    d.id = JSON.typeof(s["id"]) == "number" ? (uint32_t)(double)s["id"] : (uint32_t)i;
    d.type = JSON.typeof(s["type"]) == "number" ? (byte)(int)s["type"] : 0;
    d.value = (float)(double)s["value"];
    if (JSON.typeof(s["name"]) == "string") strlcpy(d.name, (const char*)s["name"], sizeof(d.name));
    if (JSON.typeof(s["unit"]) == "string") strlcpy(d.unit, (const char*)s["unit"], sizeof(d.unit));
    if (!d.name[0]) snprintf(d.name, sizeof(d.name), "%lu", (unsigned long)d.id);
    cleanName(d.name);
    cleanName(d.unit);
    n++;
  }
  // по id датчика — порядок в списках автопоказа не меняется от запроса к запросу
  for (byte i = 1; i < n; i++)
    for (byte j = i; j > 0 && tmp[j].id < tmp[j - 1].id; j--) { NarodSensor x = tmp[j]; tmp[j] = tmp[j - 1]; tmp[j - 1] = x; }

  if (srcMutex) xSemaphoreTake(srcMutex, portMAX_DELAY);
  memcpy(narod_sensors, tmp, sizeof(NarodSensor) * n);
  narod_count = n;
  for (byte i = 0; i < NAROD_MAX; i++) {
    nrd_values[i] = i < n ? (int)lroundf(tmp[i].value) : 0;
    nrd_kind[i] = i < n ? narodKind(tmp[i].type, tmp[i].unit) : NK_OTHER;
  }
  narod_dev_name[0] = 0;
  if (JSON.typeof(dev["name"]) == "string") {
    strlcpy(narod_dev_name, (const char*)dev["name"], sizeof(narod_dev_name));
    cleanName(narod_dev_name);
  }
  narod_status[0] = 0;
  if (srcMutex) xSemaphoreGive(srcMutex);

  if (mydata.nrd_sens_count != n) {   // запоминаем число датчиков: по нему при загрузке проверяются слоты автопоказа
    mydata.nrd_sens_count = n;
    settingsChanged();
  }
  log_add('I', "Narodmon: %d sensors on device %s", n, mydata.NarodmoonID);
  narodmonTimer.setInterval(NARODMON_UPDATE_INTERVAL);
  narodmonTimer.reset();
}

void getTemp2(byte i)
{
  if (i == 0) {
    String serverPath = "http://api.openweathermap.org/data/2.5/weather?q=" + urlEncode(mydata.owCity) + "&APPID=" + urlEncode(mydata.owMapApiKey) + "&units=metric";
    String jsonBuffer = httpGETRequest(serverPath.c_str());
    JSONVar myObject = JSON.parse(jsonBuffer);
    if (JSON.typeof(myObject) == "undefined") {
      log_add('W', "OWM JSON parse failed");
      return;
    }
    // ответ без данных (HTTP-ошибка даёт "{}", неверный ключ — сообщение об ошибке): прежние значения
    // не трогать. Проверять именно "object" / "number": обращение к отсутствующему ключу в Arduino_JSON
    // создаёт его со значением null (тип "null", а не "undefined"), а null в числе — мусор
    // (температура 2147483647, давление и влажность 0)
    if (!myObject.hasOwnProperty("main") || JSON.typeof(myObject["main"]) != "object") {
      log_add('W', "OWM response without data, raw: %.80s", jsonBuffer.c_str());
      return;
    }
    JSONVar m = myObject["main"];
    if (!m.hasOwnProperty("temp") || JSON.typeof(m["temp"]) != "number") {
      log_add('W', "OWM response without temperature, raw: %.80s", jsonBuffer.c_str());
      return;
    }
    double t = (double)m["temp"];
    if (t < -90 || t > 70) {
      log_add('W', "OWM temperature out of range: %.1f", t);
      return;
    }
    optemperature = (int)(t < 0 ? t - 0.5 : t + 0.5);   // округление, а не отбрасывание дробной части
    owm_valid = true;
    if (m.hasOwnProperty("pressure") && JSON.typeof(m["pressure"]) == "number") oppressure = (int)(double)m["pressure"];
    if (m.hasOwnProperty("humidity") && JSON.typeof(m["humidity"]) == "number") ophumidity = (int)(double)m["humidity"];
    log_add('I', "OWM update opt=%d press=%d hum=%d", optemperature, oppressure, ophumidity);

    // строки списка автопоказа собирает loop1 из этих чисел (rebuildSensorsAutoShowSelect)
  } else if (i == 1) {
    narodmonUpdate(true);
  }
}

void rebuildSensorsAutoShowSelect()
{
  SensorsAutoShowSelect2 = ",";
  for (byte i = 0; i < sizeof(autoshow_value_map); i++) autoshow_value_map[i] = AUTOSHOW_SRC_NONE;
  byte optionIdx = 0;
  bool hasItem = false;

  // пункты погоды есть всегда (пока данных нет — «--»), иначе номера остальных пунктов
  // сдвигаются и в слотах автопоказа оказывается не тот датчик
  for (byte k = AUTOSHOW_SRC_OWM_TEMP; k <= AUTOSHOW_SRC_OWM_HUM; k++) {
    int v = k == AUTOSHOW_SRC_OWM_TEMP ? optemperature : k == AUTOSHOW_SRC_OWM_PRESS ? oppressure : ophumidity;
    const char* unit = k == AUTOSHOW_SRC_OWM_TEMP ? "*" : k == AUTOSHOW_SRC_OWM_PRESS ? "mHg" : "%";
    String item = (owm_valid ? String(v) : String("--")) + unit;
    if (hasItem) SensorsAutoShowSelect2 += ",";
    SensorsAutoShowSelect2 += item;
    optionIdx++;
    if (optionIdx < sizeof(autoshow_value_map)) autoshow_value_map[optionIdx] = k;
    hasItem = true;
  }

  String extra[4];
  byte extraSrc[4] = {AUTOSHOW_SRC_BTC, AUTOSHOW_SRC_ETH, AUTOSHOW_SRC_USD_RUB, AUTOSHOW_SRC_DATE};
  extra[0] = String(pricebtc) + "$ BTC";
  extra[1] = String(priceeth) + "$ ETH";
  extra[2] = String(usdRubRate) + " RUB/USD";
  extra[3] = String(dayOfMonth) + "." + String(month + 1) + "." + String(year);
  for (byte k = 0; k < 4; k++) {
    if (hasItem) SensorsAutoShowSelect2 += ",";
    SensorsAutoShowSelect2 += extra[k];
    optionIdx++;
    if (optionIdx < sizeof(autoshow_value_map)) autoshow_value_map[optionIdx] = extraSrc[k];
    hasItem = true;
  }

  // датчики narodmon: пока прибор не опрошен, показываем столько пунктов, сколько было при прошлом опросе
  if (srcMutex) xSemaphoreTake(srcMutex, portMAX_DELAY);
  byte nrdCount = narod_count ? narod_count : min<byte>(mydata.nrd_sens_count, NAROD_MAX);
  for (byte k = 0; k < nrdCount; k++) {
    String item;
    if (k < narod_count) {
      item = narodWebValue(narod_sensors[k]);
      item += " ";
      item += narod_sensors[k].name;
    } else {
      item = "narodmon " + String(k + 1);
    }
    if (hasItem) SensorsAutoShowSelect2 += ",";
    SensorsAutoShowSelect2 += item;
    optionIdx++;
    if (optionIdx < sizeof(autoshow_value_map)) autoshow_value_map[optionIdx] = AUTOSHOW_SRC_NRD_BASE + k;
    hasItem = true;
  }
  if (srcMutex) xSemaphoreGive(srcMutex);
  byte sel1 = mydata.autoshow_select[1];
  byte sel2 = mydata.autoshow_select[2];
  byte src1 = sel1 < sizeof(autoshow_value_map) ? autoshow_value_map[sel1] : AUTOSHOW_SRC_NONE;
  byte src2 = sel2 < sizeof(autoshow_value_map) ? autoshow_value_map[sel2] : AUTOSHOW_SRC_NONE;
  log_add('D', "SELECTLIST len=%d sel1=%d src1=%d sel2=%d src2=%d list=%s",
          SensorsAutoShowSelect2.length(), sel1, src1, sel2, src2, SensorsAutoShowSelect2.c_str());
}
