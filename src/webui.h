#include <lang.h>
#include <repart.h>

// Экономия флеша: макросы GyverPortal разворачивают вызовы со строковыми аргументами по умолчанию
// в каждом месте страницы (~150 раз). Через отдельные не встраиваемые функции код страницы заметно меньше
__attribute__((noinline)) void boxBegin(GPalign a) { GP.BOX_BEGIN(a); }
__attribute__((noinline)) void boxEnd() { GP.BOX_END(); }
#undef M_BOX1
#undef M_BOX2
#define M_BOX1(args) boxBegin(GP_JUSTIFY); args; boxEnd();
#define M_BOX2(align, args) boxBegin(align); args; boxEnd();

// Те же элементы GyverPortal, но строки передаются как const char* (без временных String в каждом вызове)
__attribute__((noinline)) void gpLabel(const char* v) { GP.LABEL(v); }
__attribute__((noinline)) void gpLabel(const String& v) { GP.LABEL(v); }
__attribute__((noinline)) void gpLabel(const __FlashStringHelper* v) { GP.LABEL(String(v)); }
__attribute__((noinline)) void gpSwitch(const char* id, bool v, PGM_P st = GP_GREEN) { GP.SWITCH(id, v, st); }
__attribute__((noinline)) void gpCheck(const char* id, bool v, PGM_P st = GP_GREEN) { GP.CHECK(id, v, st); }
__attribute__((noinline)) void gpSpinner(const char* id, float v, float mn, float mx, float step, uint16_t dec, PGM_P st, const char* w, bool dis) { GP.SPINNER(id, v, mn, mx, step, dec, st, w, dis); }
__attribute__((noinline)) void gpSlider(const char* id, float v, float mn, float mx, float step, uint8_t dec, PGM_P st) { GP.SLIDER(id, v, mn, mx, step, dec, st); }
__attribute__((noinline)) void gpSelect(const char* id, const char* list, int sel, bool nums = 0, bool dis = 0, bool rel = 0) { GP.SELECT(id, list, sel, nums, dis, rel); }
__attribute__((noinline)) void gpSelect(const char* id, const String& list, int sel, bool nums = 0, bool dis = 0, bool rel = 0) { GP.SELECT(id, list, sel, nums, dis, rel); }
__attribute__((noinline)) void gpButtonMini(const char* id, const char* text, const char* tar = "", PGM_P st = GP_GREEN, const char* w = "", bool dis = 0, bool rel = 0) { GP.BUTTON_MINI(id, text, tar, st, w, dis, rel); }
__attribute__((noinline)) void gpButtonMini(const char* id, const String& text, const char* tar = "", PGM_P st = GP_GREEN, const char* w = "", bool dis = 0, bool rel = 0) { GP.BUTTON_MINI(id, text, tar, st, w, dis, rel); }
__attribute__((noinline)) void gpText(const char* id, const char* place, const char* value, const char* w, int maxlen = 0) { GP.TEXT(id, place, value, w, maxlen); }
__attribute__((noinline)) void gpText(const char* id, const char* place, const String& value, const char* w, int maxlen = 0) { GP.TEXT(id, place, value, w, maxlen); }

byte buzzerIntervalToIdx(byte interval) {
  if (interval == 10) return 1;
  if (interval == 30) return 2;
  if (interval == 60) return 3;
  return 0;
}

byte buzzerIdxToInterval(byte idx) {
  if (idx == 1) return 10;
  if (idx == 2) return 30;
  if (idx == 3) return 60;
  return 5;
}

// Строки уровней яркости «порог, лк — яркость, % — удалить» и кнопка добавления.
// Имена полей: <pLux>N, <pPct>N, <pRm>N, addId. У первого уровня порог всегда 0 (поле неактивно).
void levelRows(const char* pLux, const char* pPct, const char* pRm, const char* addId, const uint16_t* lux, const byte* pct, byte n)
{
  for (byte i = 0; i < n; i++) {
    char nm[12];
    snprintf(nm, sizeof(nm), "%d:", i + 1);
    M_BOX(GP_LEFT,
      gpLabel(nm);
      snprintf(nm, sizeof(nm), "%s%d", pLux, i);
      GP.NUMBER(nm, "", lux[i], "70px", i == 0);
      snprintf(nm, sizeof(nm), "%s%d", pPct, i);
      gpSlider(nm, pct[i], 0, 100, 1, 0, GP_BLUE);
      if (i > 0 && n > 2) {
        snprintf(nm, sizeof(nm), "%s%d", pRm, i);
        gpButtonMini(nm, "X", "", GP_RED, "20px", 0, 1);
      }
    );
  }
  if (n < BRIGHT_MAX_LEVELS) {
    gpButtonMini(addId, BRIGHT_ADD[mydata.lng], "", GP_BLUE, "90px", 0, 1);
    GP.BREAK();
  }
}

// Обработка полей levelRows. Возвращает яркость (%) изменённого уровня для предпросмотра или -1.
int levelActions(const char* pLux, const char* pPct, const char* pRm, const char* addId, uint16_t* lux, byte* pct, byte& n, byte& cur)
{
  int preview = -1;
  for (byte i = 0; i < n; i++) {
    char nm[12];
    snprintf(nm, sizeof(nm), "%s%d", pLux, i);
    if (i > 0 && ui.click(nm)) lux[i] = constrain(ui.getInt(nm), 0, 65535);
    snprintf(nm, sizeof(nm), "%s%d", pPct, i);
    if (ui.click(nm)) {
      pct[i] = constrain(ui.getInt(nm), 0, 100);
      preview = pct[i];
    }
    snprintf(nm, sizeof(nm), "%s%d", pRm, i);
    if (i > 0 && n > 2 && ui.click(nm)) {
      for (byte j = i; j < n - 1; j++) {
        lux[j] = lux[j + 1];
        pct[j] = pct[j + 1];
      }
      n--;
      if (cur >= n) cur = n - 1;
      break;
    }
  }
  if (ui.click(addId) && n < BRIGHT_MAX_LEVELS) {
    uint32_t last = lux[n - 1];
    lux[n] = (uint16_t)min<uint32_t>(last ? last * 2 : 10, 65535);
    pct[n] = pct[n - 1];
    n++;
  }
  return preview;
}

// Таблица датчиков narodmon: слева имя (переносится) и вид датчика мелко под ним,
// справа значение без переноса. live — значения обновляются на странице (label id=nrdN).
// Вызывать под srcMutex.
void narodTable(bool live) {
  if (!narod_count) return;
  GP.SEND(F("<table style='width:100%;border-collapse:collapse;table-layout:fixed'>"));
  for (byte i = 0; i < narod_count; i++) {
    const NarodSensor& s = narod_sensors[i];
    String row = F("<tr><td style='text-align:left;padding:3px 0;overflow-wrap:anywhere'>");
    row += s.name;
    row += F("<br><small style='opacity:.6'>");
    row += NAROD_KIND_NAMES[mydata.lng][narodKind(s.type, s.unit)];
    row += F("</small></td><td style='width:38%;text-align:right;white-space:nowrap;vertical-align:middle;color:#3b3ebd'>");
    if (live) {
      row += F("<label id='nrd");
      row += i;
      row += F("' style='color:#3b3ebd'>");
    }
    row += narodWebValue(s);
    if (live) row += F("</label>");
    row += F("</td></tr>");
    GP.SEND(row);
  }
  GP.SEND(F("</table>"));
}

// ---------- Вход в веб-интерфейс ----------
// У каждого браузера своя сессия: после входа он получает случайный токен в cookie (nxs).
// Раньше вход был общим флагом — после входа владельца страница открывалась с любого устройства в сети.
#define WEB_SESSIONS 4
#define WEB_SESSION_TTL (30UL * 24 * 3600 * 1000)   // 30 дней без обращений
struct WebSession {
  char tok[17];
  uint32_t last;
};
WebSession webSessions[WEB_SESSIONS];
byte webLoginFails = 0;
uint32_t webLoginBlockUntil = 0;

String sessionCookie() {
  if (!ui.server.hasHeader("Cookie")) return "";
  String c = ui.server.header("Cookie");
  int p = c.indexOf("nxs=");
  if (p < 0) return "";
  return c.substring(p + 4, p + 4 + 16);
}

bool sessionValid() {
  String t = sessionCookie();
  if (t.length() != 16) return false;
  uint32_t now = millis();
  for (byte i = 0; i < WEB_SESSIONS; i++) {
    WebSession& s = webSessions[i];
    if (s.tok[0] && t.equals(s.tok)) {
      if (now - s.last > WEB_SESSION_TTL) {
        s.tok[0] = 0;
        return false;
      }
      s.last = now;
      return true;
    }
  }
  return false;
}

void sessionCreate() {
  uint32_t now = millis();
  byte slot = 0;
  for (byte i = 0; i < WEB_SESSIONS; i++) {
    if (!webSessions[i].tok[0]) { slot = i; break; }
    if (now - webSessions[i].last > now - webSessions[slot].last) slot = i;   // самая давняя
  }
  snprintf(webSessions[slot].tok, sizeof(webSessions[slot].tok), "%08lx%08lx",
           (unsigned long)esp_random(), (unsigned long)esp_random());
  webSessions[slot].last = now;
  ui.server.sendHeader("Set-Cookie", String("nxs=") + webSessions[slot].tok + "; Path=/; Max-Age=2592000; HttpOnly; SameSite=Strict");
}

void sessionDrop() {
  String t = sessionCookie();
  for (byte i = 0; i < WEB_SESSIONS; i++)
    if (webSessions[i].tok[0] && t.equals(webSessions[i].tok)) webSessions[i].tok[0] = 0;
  ui.server.sendHeader("Set-Cookie", "nxs=; Path=/; Max-Age=0");
}

// Прошивка через вкладку «Прошивка»: свой обработчик вместо встроенного в GyverPortal,
// который принимает файл без проверки входа
bool webOtaAllowed = false;

void webOtaUpload() {
  HTTPUpload& u = ui.server.upload();
  if (u.status == UPLOAD_FILE_START) {
    webOtaAllowed = sessionValid() && u.name == "firmware" && u.filename.endsWith(".bin");
    if (!webOtaAllowed) {
      log_add('W', "Web OTA rejected (login required, not firmware or not a .bin)");
      return;
    }
    fd.updateNow();   // сохранить отложенные изменения настроек до перезагрузки
    if (Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) log_add('I', "Web OTA firmware start");
    else log_add('W', "Web OTA begin failed: %s", Update.errorString());
    return;
  }
  if (!webOtaAllowed) return;
  if (u.status == UPLOAD_FILE_WRITE) {
    if (!Update.hasError()) Update.write(u.buf, u.currentSize);
  } else if (u.status == UPLOAD_FILE_END) {
    if (Update.end(true)) log_add('I', "Web OTA done, %u bytes", (unsigned)u.totalSize);
    else log_add('W', "Web OTA failed: %s", Update.errorString());
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    webOtaAllowed = false;
  }
}

void webOtaFinish() {
  if (!webOtaAllowed) {
    ui.server.send(403, "text/plain", "Forbidden: log in first");
    return;
  }
  webOtaAllowed = false;
  if (Update.hasError() || !Update.isFinished()) {
    ui.server.send(500, "text/plain", String("Update error: ") + Update.errorString());
    return;
  }
  ui.server.send(200, "text/html", F("<meta http-equiv='refresh' content='15; url=/'>OK, restarting..."));
  delay(500);
  ESP.restart();
}

// Журнал в HTML (новые записи сверху). Время — часы, если время синхронизировано, иначе — время работы
String logHtml(uint32_t& seq) {
  static LogEntry copy[LOG_ENTRIES];
  byte n, w;
  portENTER_CRITICAL(&logMux);
  memcpy(copy, log_entries, sizeof(copy));
  n = log_count;
  w = log_write_idx;
  seq = log_seq;
  portEXIT_CRITICAL(&logMux);
  if (n == 0) return String("<div class='logrow'>") + LOG_EMPTY[mydata.lng] + "</div>";
  uint32_t now = millis();
  long nowSec = (long)hour * 3600L + minute * 60L + second;
  String out;
  out.reserve(n * 80);
  for (byte k = 0; k < n; k++) {
    const LogEntry& e = copy[(w + LOG_ENTRIES - 1 - k) % LOG_ENTRIES];
    char ts[16];
    if (time_synced) {
      long t = nowSec - (long)((now - e.time) / 1000UL);
      t %= 86400L;
      if (t < 0) t += 86400L;
      snprintf(ts, sizeof(ts), "%02ld:%02ld:%02ld", t / 3600, (t / 60) % 60, t % 60);
    } else {
      unsigned long u = e.time / 1000UL;
      snprintf(ts, sizeof(ts), "+%lu:%02lu:%02lu", u / 3600, (u / 60) % 60, u % 60);
    }
    const char* cls = e.level == 'E' ? "logE" : e.level == 'W' ? "logW" : logIsDebug(e.level) ? "logD" : "logI";
    out += F("<div class='logrow "); out += cls; out += F("'><span class='logts'>");
    out += ts; out += ' '; out += e.level; out += F("</span> ");
    for (const char* c = e.msg; *c; c++) {   // текст может прийти из сети (SSID, ответы серверов)
      if (*c == '<') out += F("&lt;");
      else if (*c == '>') out += F("&gt;");
      else if (*c == '&') out += F("&amp;");
      else out += *c;
    }
    out += F("</div>");
  }
  return out;
}

// /logdata?s=N — журнал для вкладки «Лог»: 204, если не изменился с записи N, иначе "seq\nHTML"
void webLogData() {
  if (!sessionValid()) {
    ui.server.send(403, "text/plain", "Forbidden");
    return;
  }
  if (ui.server.hasArg("s") && (uint32_t)ui.server.arg("s").toInt() == log_seq) {
    ui.server.send(204, "text/plain", "");
    return;
  }
  uint32_t seq;
  String html = logHtml(seq);
  ui.server.sendHeader("Cache-Control", "no-store");
  ui.server.send(200, "text/plain; charset=utf-8", String(seq) + "\n" + html);
}

void setupWebSecurity() {
  static const char* hdrs[] = {"Cookie"};
  ui.server.collectHeaders(hdrs, 1);
  ui.server.on("/GP_OTAupload", HTTP_POST, webOtaFinish, webOtaUpload);
  ui.server.on("/logdata", HTTP_GET, webLogData);
}

// Вкладка «Инфо»
// Файлы LittleFS (с подпапками) для списка на вкладке и кнопок удаления
#define FS_LIST_MAX 24
String fsNames[FS_LIST_MAX];
uint32_t fsSizes[FS_LIST_MAX];
byte fsCount = 0;

void fsCollect(const char* dir) {
  File d = LittleFS.open(dir);
  if (!d || !d.isDirectory()) return;
  for (File f = d.openNextFile(); f && fsCount < FS_LIST_MAX; f = d.openNextFile()) {
    String p = f.path();
    if (f.isDirectory()) fsCollect(p.c_str());
    else {
      fsNames[fsCount] = p;
      fsSizes[fsCount] = f.size();
      fsCount++;
    }
  }
}

__attribute__((noinline)) void infoHead(const char* title) {
  GP.SEND(F("<tr><td colspan=2 align=center><b>")); GP.SEND(title); GP.SEND(F("</b><hr></td></tr>"));
}
__attribute__((noinline)) void infoRow(const char* k, const String& v) {
  GP.SEND(F("<tr><td align=left>")); GP.SEND(k); GP.SEND(F("</td><td align=right>")); GP.SEND(v); GP.SEND(F("</td></tr>"));
}

const char* resetReasonName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "Power on";
    case ESP_RST_EXT:      return "External reset";
    case ESP_RST_SW:       return "Software restart";
    case ESP_RST_PANIC:    return "Crash (panic)";
    case ESP_RST_INT_WDT:  return "Interrupt watchdog";
    case ESP_RST_TASK_WDT: return "Task watchdog";
    case ESP_RST_WDT:      return "Watchdog";
    case ESP_RST_DEEPSLEEP:return "Deep sleep";
    case ESP_RST_BROWNOUT: return "Brownout (power)";
    case ESP_RST_SDIO:     return "SDIO";
    default:               return "Unknown";
  }
}

void infoPage() {
  char b[48];
  GP.SEND(F("<table style='width:100%'>"));
  infoHead("Network");
  wifi_mode_t m = WiFi.getMode();
  infoRow("WiFi Mode", m == WIFI_AP ? "AP" : (m == WIFI_STA ? "STA" : "AP_STA"));
  if (m != WIFI_AP) {
    infoRow("SSID", WiFi.SSID());
    infoRow("Local IP", WiFi.localIP().toString());
    infoRow("Gateway", WiFi.gatewayIP().toString());
    snprintf(b, sizeof(b), "%d dBm", WiFi.RSSI());
    infoRow("RSSI", b);
  }
  if (m != WIFI_STA) infoRow("AP IP", WiFi.softAPIP().toString());
  infoRow("mDNS", String(YOUR_HOSTNAME) + ".local");
  infoRow("MAC Address", WiFi.macAddress());

  infoHead("Memory");
  snprintf(b, sizeof(b), "%u kB (min %u kB)", ESP.getFreeHeap() / 1024, ESP.getMinFreeHeap() / 1024);
  infoRow("Free Heap", b);
  snprintf(b, sizeof(b), "%u / %u kB", ESP.getSketchSize() / 1024, ESP.getFreeSketchSpace() / 1024);
  infoRow("Firmware", b);
  snprintf(b, sizeof(b), "%u / %u kB", (unsigned)(LittleFS.usedBytes() / 1024), (unsigned)(LittleFS.totalBytes() / 1024));
  infoRow("LittleFS", b);
  snprintf(b, sizeof(b), "%u MB", ESP.getFlashChipSize() / (1024 * 1024));
  infoRow("Flash", b);

  infoHead("LittleFS");
  fsCount = 0;
  fsCollect("/");
  if (!fsCount) infoRow("—", "no files");
  for (byte i = 0; i < fsCount; i++) {
    GP.SEND(F("<tr><td align=left>")); GP.SEND(fsNames[i]);
    GP.SEND(F("</td><td align=right>"));
    snprintf(b, sizeof(b), "%u B ", (unsigned)fsSizes[i]);
    GP.SEND(b);
    if (fsNames[i] != "/setting.dat") {   // настройки удалить нельзя, остальное — остатки старых прошивок
      snprintf(b, sizeof(b), "fsdel/%d", i);   // номер файла — после «/» (clickNameSub)
      gpButtonMini(b, "X", "", GP_RED, "30px", 0, 1);
    }
    GP.SEND(F("</td></tr>"));
  }

  infoHead("Flash layout");
  infoRow("Table", repartLayoutName());
  {
    const esp_partition_t* run = esp_ota_get_running_partition();
    snprintf(b, sizeof(b), "%s @0x%x", run ? run->label : "?", run ? (unsigned)run->address : 0);
    infoRow("Running", b);
    const char* why;
    if (repartEligible(why)) {
      bool armed = repart_armed_ms && millis() - repart_armed_ms < 60000UL;
      GP.SEND(F("<tr><td colspan=2 align=left>"));
      GP.SEND(REPART_NOTE[mydata.lng]);
      GP.SEND(F("</td></tr><tr><td colspan=2 align=center>"));
      if (armed) gpButtonMini("repart_go", REPART_CONFIRM[mydata.lng], "", GP_RED, "", 0, 1);
      else gpButtonMini("repart_arm", REPART_BTN[mydata.lng], "", GP_BLUE, "", 0, 1);
      GP.SEND(F("</td></tr>"));
    } else if (why[0] && strcmp(why, "already min_spiffs") != 0) {
      infoRow("Repartition", why);
    }
  }

  infoHead("System");
  snprintf(b, sizeof(b), "%s rev %d, %u MHz", ESP.getChipModel(), ESP.getChipRevision(), ESP.getCpuFreqMHz());
  infoRow("Chip", b);
  uint32_t s = millis() / 1000UL;
  snprintf(b, sizeof(b), "%lud %02lu:%02lu:%02lu", (unsigned long)(s / 86400UL), (unsigned long)(s / 3600UL % 24), (unsigned long)(s / 60UL % 60), (unsigned long)(s % 60));
  infoRow("Uptime", b);
  infoRow("Last reset", resetReasonName());
  if (time_synced) {
    snprintf(b, sizeof(b), "%02d:%02d:%02d %02d.%02d.%02d", hour, minute, second, dayOfMonth, month + 1, year);
    infoRow("Time", b);
  } else infoRow("Time", "not synced");

  infoHead("Version");
  infoRow("Firmware", YOUR_HOSTNAME " " __DATE__ " " __TIME__);
  infoRow("SDK", ESP.getSdkVersion());
  infoRow("GyverPortal", GP_VERSION);
  GP.SEND(F("</table>"));
}

// Значение из веб-запроса в допустимых пределах (страница ограничивает их только в браузере)
template <typename T>
bool clickClamp(const char* name, T& v, long lo, long hi) {
  if (!ui.click(name)) return false;
  v = (T)constrain((long)ui.getInt(name), lo, hi);
  return true;
}

void alarmDefaults(AlarmCfg& a);   // setup.h

// JS для живого обновления кнопки «Старт / Стоп» (через скрытый _eval в GP.UPDATE)
String testButtonJs(const char* id, bool playing) {
  String js = F("var b=getEl('");
  js += id;
  js += F("');if(b){b.innerHTML='");
  js += playing ? ALARM_TEST_STOP[mydata.lng] : ALARM_TEST_START[mydata.lng];
  js += F("';b.style.background='");
  js += FPSTR(playing ? GP_RED : GP_GREEN);
  js += F("';}");
  return js;
}

void build() {
  GP.BUILD_BEGIN(500);
  GP.THEME(GP_DARK);
// .spinBtn: у кнопок «−»/«+» спиннера браузер добавляет свои отступы, и в узкой кнопке знак уезжает вбок
GP.TAG_RAW(F("style"), F("label,input,select,button{font-size:16px!important;}.thinText{font-size:16px!important;}"
  ".logbox{width:100%;text-align:left;font-family:monospace;font-size:13px;line-height:1.35;overflow-wrap:anywhere}"
  ".logrow{padding:2px 0;border-bottom:1px solid #2a2d33}.logts{color:#888}.logW{color:#e6a23c}.logE{color:#f56c6c}.logD{color:#8a8f98}"
  ".aldays{display:flex;flex-wrap:wrap;justify-content:space-between;width:100%;margin:2px 0 8px}"
  ".alday{display:flex;flex-direction:column;align-items:center;min-width:40px}.alday label{margin:0!important}"
  ".spinBtn{padding:0!important;text-align:center!important;font-family:Arial,Helvetica,sans-serif!important;font-size:24px!important;line-height:1!important;}"));
GP.THEME(GP_DARK);
  GP.TITLE(DEVICE_NAME[mydata.lng]);
  GP.PAGE_TITLE(PAGE_TITLE[mydata.lng]);
  GP.HR();
  GP.UPDATE("btc,eth,usdrub,lux,optemp,ophum,oppres,nrd0,nrd1,nrd2,nrd3,nrd4,nrd5,nrd6,nrd7,blvl,bpct,llvl,lpct,altst,bztst");
  if (!curReqAuth) {
    GP.BLOCK_THIN_BEGIN();
    GP.FORM_BEGIN("/login");
    M_BOX(GP_CENTER, gpLabel(WEB_LOGIN_TITLE[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(WEB_LOGIN_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, GP.PASS("login_pass", "Password", "", "100%", 31, "", false, true);););
    GP.BREAK();
    M_BOX(GP_CENTER, GP.SUBMIT_MINI(WEB_LOGIN_BUTTON[mydata.lng], GP_BLUE););
    GP.FORM_END();
    GP.BLOCK_END();
    GP.BUILD_END();
    return;
  }

  GP.NAV_TABS_LINKS("/,/setting,/info,/firmware,/log", TAB_LINKS_NAMES[mydata.lng], GP_BLUE);

  if (ui.uri("/setting")) {
    GP.FORM_BEGIN("/setting");

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(SETTING_TIME_NAME[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(SETTING_NTP_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpText("ntp", "Ntp", mydata.NTPserver, "100%");););
    M_BOX(GP_LEFT, gpLabel(SETTING_TIMEZONE_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("timeZone", SETTING_TIMEZONE_GMT, mydata.GMT + 12, 0);););
    M_BOX(GP_CENTER, gpButtonMini("sntp_btn", SETTING_NTP_SYNC_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
    
  M_BOX(GP_LEFT, gpLabel(SETTING_NTP_PERIODIC[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("ntp_sync_enable", mydata.ntp_sync_enable, GP_BLUE);););
  M_BOX(GP_LEFT, gpLabel(SETTING_NTP_PERIODIC_LABEL[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("ntp_sync_interval", mydata.ntp_sync_interval, 10, 1440, 10, 0, GP_BLUE, "50px", 0);););
GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(SETTING_NETWORK_CONNECTION[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, gpButtonMini("scan_btn", SETTING_NETWORK_SCAN_BTN[mydata.lng], "", GP_BLUE, "", 0, 1); M_BOX(GP_RIGHT, gpSelect("WiFi_List_Select", WiFI_List, scan_list_idx, 0, 0, 1);););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(SETTING_NETWORK_WIFI_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpText("lg", "Login", mydata.ssid, "100%");););
    M_BOX(GP_LEFT, gpLabel(SETTING_NETWORK_WIFI_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, gpText("ps", "Password", mydata.wifi_pass, "100%", sizeof(mydata.wifi_pass) - 1);));
    GP.BREAK();
    M_BOX(GP_CENTER, gpButtonMini("wifi_btn", SETTING_WIFI_CONNECT_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
  GP.BREAK();
  M_BOX(GP_CENTER, gpButtonMini("wifi_forget", SETTING_WIFI_FORGET_BTN[mydata.lng], "", GP_RED, "", 0, 1););
GP.BLOCK_END();
  GP.FORM_END();

  GP.FORM_BEGIN("/change_pass");
  GP.BLOCK_THIN_BEGIN();
  M_BOX(GP_CENTER, gpLabel(SETTING_WEB_AUTH_NAME[mydata.lng]););
  GP.HR();
  M_BOX(GP_LEFT, gpLabel(SETTING_WEB_AUTH_OLD_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, GP.PASS("web_old_pass", "Old password", "", "100%", 31, "", false, false);););
  M_BOX(GP_LEFT, gpLabel(SETTING_WEB_AUTH_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, GP.PASS("web_new_pass", "New password", "", "100%", 31, "", false, false);););
  GP.BREAK();
  M_BOX(GP_CENTER, GP.SUBMIT_MINI(SETTING_WEB_AUTH_SAVE_BTN[mydata.lng], GP_BLUE););   // как остальные кнопки настроек
  GP.BLOCK_END();
  GP.FORM_END();

  GP.FORM_BEGIN("/setting");
  GP.BLOCK_THIN_BEGIN();
M_BOX(GP_CENTER, GP.LABEL(F("<a href=\"https://openweathermap.org\" target=\"_blank\">OpenWeatherMap.org</a>"), "", GP_DEFAULT, 0, 1););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(SETTING_OP_APIKEY[mydata.lng]); M_BOX(GP_RIGHT, gpText("ap", "ApiKey", mydata.owMapApiKey, "100%");););
    M_BOX(GP_LEFT, gpLabel(SETTING_OP_CITY[mydata.lng]); M_BOX(GP_RIGHT, gpText("ct", "City", mydata.owCity, "100%");););
    GP.BREAK();
    M_BOX(GP_CENTER, gpButtonMini("op_btn", SETTING_OP_SYNC_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(SETTING_NAROD_NAME[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(SETTING_NAROD_APIKEY[mydata.lng]); M_BOX(GP_RIGHT, gpText("api_narod", "ApiKey", mydata.NarodmoonApi, "100%");););
    M_BOX(GP_LEFT, gpLabel(SETTING_NAROD_ID[mydata.lng]); M_BOX(GP_RIGHT, gpText("id_narod", "ID", mydata.NarodmoonID, "45%", 4);););
    GP.BREAK();
    M_BOX(GP_CENTER, gpLabel(SETTING_NAROD_SENSORS_LABEL[mydata.lng]););
    GP.HR();
    if (!mydata.NarodmoonApi[0] || !mydata.NarodmoonID[0]) {
      M_BOX(GP_CENTER, gpLabel(NAROD_NOT_SET[mydata.lng]););
    } else {
      // датчики найдены автоматически (narodmonUpdate), вид определён по коду type / единице
      xSemaphoreTake(srcMutex, portMAX_DELAY);
      if (narod_dev_name[0]) { M_BOX(GP_CENTER, gpLabel(narod_dev_name);); }
      if (narod_status[0]) { M_BOX(GP_CENTER, GP.LABEL(narod_status, "", GP_RED);); }
      else if (!narod_count) { M_BOX(GP_CENTER, gpLabel(NAROD_NONE[mydata.lng]);); }
      narodTable(false);
      xSemaphoreGive(srcMutex);
    }
    M_BOX(GP_CENTER, gpButtonMini("narod_btn", SETTING_NAROD_SYNC_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_LEFT, gpLabel(SETTING_LANGUAGE[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("lng", SETTING_LANGUAGE_ARRAY, mydata.lng, 0, 0, 1);); GP.BREAK(););
    M_BOX(GP_LEFT, gpLabel(DISPLAY_SECONDS_SWITCH[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("seconds_switch", mydata.seconds_switch, GP_BLUE);););
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(REBOOT_LABEL[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(REBOOT_ENABLE[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("reboot_enable", mydata.reboot_enable, GP_BLUE);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(REBOOT_TIME[mydata.lng]);
      gpSpinner("reboot_hour", mydata.reboot_hour, 0, 23, 1, 0, GP_BLUE, "40px", 0);
      gpLabel(":");
      gpSpinner("reboot_min", mydata.reboot_minute, 0, 59, 1, 0, GP_BLUE, "40px", 0);
    );
    GP.BREAK();
    GP.BLOCK_END();

    gpButtonMini("rst", SETTING_RESTART_BTN[mydata.lng], "", GP_BLUE, "", 0, 1);
    GP.FORM_END();

  } else if (ui.uri("/info")) {
    GP.BLOCK_THIN_BEGIN();
    infoPage();   // вместо GP.SYSTEM_INFO: то же самое компактнее (~4 КБ флеша) плюс версия и причина перезагрузки
    GP.BLOCK_END();

  } else if (ui.uri("/firmware")) {
    GP.BLOCK_THIN_BEGIN();
    // только прошивка: образ файловой системы стёр бы настройки, а другие файлы прошивке не нужны
    GP.OTA_FIRMWARE("OTA firmware", GP_BLUE);
    GP.BLOCK_END();

  } else if (ui.uri("/log")) {
    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(LOG_TITLE[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(LOG_VERBOSE[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("log_verbose", log_verbose, GP_BLUE);););
    M_BOX(GP_CENTER, gpButtonMini("log_clear", LOG_CLEAR[mydata.lng], "", GP_RED, "", 0, 1););
    GP.HR();
    // новые записи сверху; страница сама подгружает изменения раз в 2 с (/logdata)
    uint32_t seq;
    String html = logHtml(seq);
    GP.SEND(F("<div id='logbox' class='logbox'>"));
    GP.SEND(html);
    GP.SEND(F("</div>\n<script>var _ls="));
    GP.SEND(String(seq));
    GP.SEND(F(";setInterval(function(){if(document.hidden)return;fetch('/logdata?s='+_ls).then(function(r){return r.status==200?r.text():null})"
              ".then(function(t){if(!t)return;var i=t.indexOf('\\n');_ls=t.slice(0,i);getEl('logbox').innerHTML=t.slice(i+1);}).catch(function(){})},2000);</script>\n"));
    GP.BLOCK_END();

  } else {
    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel("CoinGecko"););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel("BTC:"); GP.LABEL(" ", "btc"); gpLabel("$"); GP.BREAK(););
    M_BOX(GP_LEFT, gpLabel("ETH:"); GP.LABEL(" ", "eth"); gpLabel("$"); GP.BREAK(););
    M_BOX(GP_LEFT, gpLabel("USD/RUB:"); GP.LABEL(" ", "usdrub"); GP.BREAK(););
    GP.BLOCK_END();

    if (owm_valid) {
      GP.BLOCK_THIN_BEGIN();
      M_BOX(GP_CENTER, gpLabel(String("OpenWeatherMap: ") + mydata.owCity););
      GP.HR();
      M_BOX(GP_LEFT, gpLabel("Temperature:"); GP.LABEL(" ", "optemp"); gpLabel("C"); GP.BREAK(););
      M_BOX(GP_LEFT, gpLabel("Humidity:"); GP.LABEL(" ", "ophum"); gpLabel("%"); GP.BREAK(););
      M_BOX(GP_LEFT, gpLabel("Pressure:"); GP.LABEL(" ", "oppres"); gpLabel("hPa"); GP.BREAK(););
      GP.BLOCK_END();
    }

    if (mydata.NarodmoonApi[0] != '\0' && mydata.NarodmoonID[0] != '\0') {
      GP.BLOCK_THIN_BEGIN();
      M_BOX(GP_CENTER, gpLabel(F("Narodmon.ru")););
      GP.HR();
      xSemaphoreTake(srcMutex, portMAX_DELAY);
      if (narod_status[0]) { M_BOX(GP_CENTER, GP.LABEL(narod_status, "", GP_RED);); }
      narodTable(true);
      xSemaphoreGive(srcMutex);
      GP.BLOCK_END();
    }

    // Будильники: до ALARM_MAX, у каждого своё время, дни недели, мелодия, длительность и громкость
    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(ALARM_LABEL[mydata.lng]););
    GP.HR();
    if (mydata.alarm_count == 0) { M_BOX(GP_CENTER, gpLabel(ALARM_NONE[mydata.lng]);); }
    for (byte i = 0; i < mydata.alarm_count && i < ALARM_MAX; i++) {
      const AlarmCfg& a = mydata.alarms[i];
      char id[12];
      if (i) GP.HR();
      M_BOX(GP_LEFT,
        gpLabel(String(ALARM_LABEL[mydata.lng]) + " " + (i + 1));
        M_BOX(GP_RIGHT, {
          snprintf(id, sizeof(id), "al_en%d", i);
          gpSwitch(id, a.enable, GP_RED);
          snprintf(id, sizeof(id), "al_rm%d", i);
          gpButtonMini(id, "X", "", GP_RED, "30px", 0, 1);
        });
      );
      M_BOX(GP_LEFT, gpLabel(ALARM_TIME[mydata.lng]); {
        snprintf(id, sizeof(id), "al_h%d", i);
        gpSpinner(id, a.hour, 0, 23, 1, 0, GP_BLUE, "40px", 0);
        gpLabel(":");
        snprintf(id, sizeof(id), "al_m%d", i);
        gpSpinner(id, a.minute, 0, 59, 1, 0, GP_BLUE, "40px", 0);
      });
      // дни недели: подпись над галочкой, 7 колонок помещаются в ширину блока (.aldays в стиле страницы)
      M_BOX(GP_LEFT, gpLabel(ALARM_DAYS_LABEL[mydata.lng]););
      GP.SEND(F("<div class='aldays'>"));
      for (byte d = 0; d < 7; d++) {
        snprintf(id, sizeof(id), "al_d%d_%d", i, d);
        GP.SEND(F("<div class='alday'>"));
        gpLabel(ALARM_DAY_NAMES[mydata.lng][d]);
        gpCheck(id, a.days & (1 << d), GP_BLUE);
        GP.SEND(F("</div>"));
      }
      GP.SEND(F("</div>\n"));
      M_BOX(GP_LEFT, gpLabel(ALARM_MELODY[mydata.lng]); {
        snprintf(id, sizeof(id), "al_mel%d", i);
        gpSelect(id, ALARM_MELODY_OPTIONS[mydata.lng], a.melody, 0, 0, 0);
      });
      M_BOX(GP_LEFT, gpLabel(ALARM_DURATION[mydata.lng]); M_BOX(GP_RIGHT, {
        snprintf(id, sizeof(id), "al_dur%d", i);
        gpSpinner(id, a.duration, 5, 120, 5, 0, GP_BLUE, "50px", 0);
      }););
      M_BOX(GP_LEFT, gpLabel(ALARM_VOLUME[mydata.lng]); M_BOX(GP_RIGHT, {
        snprintf(id, sizeof(id), "al_vol%d", i);
        gpSpinner(id, a.volume, 0, 100, 5, 0, GP_BLUE, "50px", 0);
      }););
      // проверка мелодии с настройками этого будильника; надпись обновляется раз в секунду (GP.UPDATE "altst")
      M_BOX(GP_LEFT, gpLabel(ALARM_TEST[mydata.lng]); M_BOX(GP_RIGHT, {
        bool playing = (alarm_state == ALARM_PLAYING && alarm_active == i) || alarm_test_cmd == i + 1;
        snprintf(id, sizeof(id), "al_t%d", i);
        gpButtonMini(id, playing ? ALARM_TEST_STOP[mydata.lng] : ALARM_TEST_START[mydata.lng], "", playing ? GP_RED : GP_GREEN, "80px");
      }););
    }
    if (mydata.alarm_count < ALARM_MAX) {
      GP.HR();
      M_BOX(GP_CENTER, gpButtonMini("al_add", ALARM_ADD[mydata.lng], "", GP_BLUE, "130px", 0, 1););
    }
    GP.SEND(F("<input type='hidden' name='_eval' id='altst'>\n"));
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(BUZZER_LABEL[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(BUZZER_ENABLE[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("buzzer_enable", mydata.buzzer_enable, GP_BLUE);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(BUZZER_MELODY[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("buzzer_melody", BUZZER_MELODY_OPTIONS[mydata.lng], mydata.buzzer_melody_idx, 0, 0, 1);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(BUZZER_INTERVAL[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("buzzer_interval", BUZZER_INTERVAL_OPTIONS[mydata.lng], buzzerIntervalToIdx(mydata.buzzer_interval), 0, 0, 1);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(BUZZER_DURATION[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("buzzer_duration", mydata.buzzer_duration, 50, 2000, 50, 0, GP_BLUE, "60px", 0);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(BUZZER_VOLUME[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("buzzer_volume", mydata.buzzer_volume, 5, 100, 5, 0, GP_BLUE, "50px", 0);););
    GP.BREAK();
    // проверка сигнала: повторяется, пока не нажата «Стоп» (не дольше 30 с)
    M_BOX(GP_LEFT, gpLabel(ALARM_TEST[mydata.lng]);
      M_BOX(GP_RIGHT, {
        bool playing = buzzer_testing || buzzer_test_cmd == 1;
        gpButtonMini("buzzer_test", playing ? ALARM_TEST_STOP[mydata.lng] : ALARM_TEST_START[mydata.lng], "", playing ? GP_RED : GP_GREEN, "80px");
      });
    );
    GP.SEND(F("<input type='hidden' name='_eval' id='bztst'>\n"));
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(DISPLAY_DATA_LABEL[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(DISPLAY_DATA_SHOW_SWITCH[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("auto_show_switch", mydata.autoshow_switch, GP_BLUE); gpSpinner("autoshow_sec", mydata.autoshow_min, 5, 255, 1, 0, GP_BLUE, "50px", 0);););
    GP.BREAK();
    for (byte i = 0; i < mydata.autoshow_slots; i++) {
      char buf[20];
      snprintf(buf, sizeof(buf), "%d:", i + 1);
      M_BOX(GP_LEFT,
        gpLabel(buf);
        snprintf(buf, sizeof(buf), "sa%d", i);
        gpSelect(buf, SensorsAutoShowSelect2, mydata.autoshow_select[i + 1], 0, 0, 1);
        M_BOX(GP_RIGHT,
          snprintf(buf, sizeof(buf), "se%d", i);
          gpSpinner(buf, mydata.autoshow_select_sec[i + 1], 0, 30, 1, 0, GP_BLUE, "50px", 0);
          snprintf(buf, sizeof(buf), "rm%d", i);
          gpButtonMini(buf, "X", "", GP_RED, "20px", 0, 1);
        );
      );
      GP.BREAK();
    }
    if (mydata.autoshow_slots < 5) {
      gpButtonMini("add_slot", ADD_SLOT_BTN[mydata.lng], "", GP_BLUE, "80px", 0, 1);
      GP.BREAK();
    }
    GP.BREAK();
M_BOX(GP_LEFT, gpLabel(SETTING_ANIM_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("anim_change", SETTING_ANIM_ARRAY[mydata.lng], mydata.anim_change, 0, 0, 1);););
GP.BREAK();
M_BOX(GP_LEFT, gpLabel(SETTING_ANIM_SEC_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("anim_change_sec", mydata.anim_change_sec, 3, 300, 1, 0, GP_BLUE, "60px", 0);););


GP.BREAK();
M_BOX(GP_LEFT, gpLabel(DISPLAY_MODE_ANIM_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("animdots", DISPLAY_MODE_ANIM_ARRAY[mydata.lng], mydata.animdots, 0, 0, 1);););
#if defined(IV_13) || defined(IV_20)
GP.BREAK();
M_BOX(GP_LEFT, gpLabel(DISPLAY_DOTS_ANIM_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("iv13_dots_anim", DISPLAY_DOTS_ANIM_ARRAY[mydata.lng], mydata.iv13_dots_anim, 0, 0, 1);););
GP.BREAK();
M_BOX(GP_LEFT, gpLabel(DISPLAY_DOTS_RANDOM_SWITCH[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("dots_switch", mydata.dots_switch, GP_BLUE);););
#endif
GP.HR();
M_BOX(GP_LEFT, gpLabel(DISPLAY_SECONDS_SWITCH[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("seconds_switch", mydata.seconds_switch, GP_BLUE);););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(OFFTIME_LABEL[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("offtime_enable", mydata.offtime_enable, GP_BLUE);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(OFFTIME_START[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("offtime_start_h", mydata.offtime_start_h, 0, 23, 1, 0, GP_BLUE, "50px", 0); gpLabel(":"); gpSpinner("offtime_start_m", mydata.offtime_start_m, 0, 59, 1, 0, GP_BLUE, "50px", 0);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(OFFTIME_END[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("offtime_end_h", mydata.offtime_end_h, 0, 23, 1, 0, GP_BLUE, "50px", 0); gpLabel(":"); gpSpinner("offtime_end_m", mydata.offtime_end_m, 0, 59, 1, 0, GP_BLUE, "50px", 0);););
    GP.HR();
    GP.BLOCK_END();

  GP.BLOCK_THIN_BEGIN();
  M_BOX(GP_CENTER, gpLabel(WS2812_LABEL[mydata.lng]););
  GP.HR();
  M_BOX(GP_LEFT, gpLabel(WS2812_ENABLE[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("ws2812_enable", mydata.ws2812_enable, GP_BLUE);););
  M_BOX(GP_LEFT, gpLabel(WS2812_ANIM[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("ws2812_anim", WS2812_ANIM_ARRAY[mydata.lng], mydata.ws2812_anim, 0, 0, 1);););
  M_BOX(GP_LEFT, gpLabel(WS2812_RANDOM_SEC[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("ws2812_random_sec", mydata.ws2812_random_sec, 1, 255, 1, 0, GP_BLUE, "60px", 0);););
  GP.HR();
  M_BOX(GP_LEFT, gpLabel(SETTING_ANIM_BY_MODE[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("anim_by_mode", mydata.anim_by_mode, GP_BLUE);););
  M_BOX(GP_LEFT, gpLabel(SETTING_ANIM_TIME_MODE[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("anim_time_mode", WS2812_ANIM_ARRAY[mydata.lng], mydata.anim_time_mode, 0, 0, 1);););
  M_BOX(GP_LEFT, gpLabel(SETTING_ANIM_DATA_MODE[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("anim_data_mode", WS2812_ANIM_ARRAY[mydata.lng], mydata.anim_data_mode, 0, 0, 1);););
  GP.HR();
  GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel("VEML7700"););
    GP.HR();
    M_BOX(GP_LEFT, gpLabel("LUX:"); GP.LABEL(" ", "lux"); GP.BREAK(););
    GP.BLOCK_END();

      // Яркость подсветки WS2812: уровни по освещённости VEML7700, как у индикаторов
  if (sortLedLevels()) fd.updateNow();
  GP.BLOCK_THIN_BEGIN();
  M_BOX(GP_CENTER, gpLabel(LED_TITLE[mydata.lng]););
  GP.HR();
  if (!veml_ok) { M_BOX(GP_LEFT, gpLabel(BRIGHT_NO_SENSOR[mydata.lng]);); }
  M_BOX(GP_LEFT, gpLabel(BRIGHT_NOW[mydata.lng]); GP.LABEL(" ", "llvl"); gpLabel("—"); GP.LABEL(" ", "lpct"); gpLabel("%"););
  GP.HR();
  M_BOX(GP_LEFT, gpLabel(BRIGHT_AUTO[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("veml_enable", mydata.veml_enable, GP_BLUE);););
  M_BOX(GP_LEFT, gpLabel(BRIGHT_MANUAL[mydata.lng]); M_BOX(GP_RIGHT, gpSlider("led_man", mydata.led_manual, 0, 100, 1, 0, GP_BLUE);););
  GP.HR();
  M_BOX(GP_CENTER, gpLabel(BRIGHT_LEVELS_LABEL[mydata.lng]););
  levelRows("ll", "lp", "lrm", "l_add", mydata.led_lux, mydata.led_pct, mydata.led_levels);
  M_BOX(GP_LEFT, gpLabel(BRIGHT_HYST[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("l_hyst", mydata.led_hyst, 0, 50, 1, 0, GP_BLUE, "50px", 0);););
  GP.BLOCK_END();
  // Яркость индикаторов: уровни по освещённости VEML7700 (перенесено из прошивки NixieClock_IV13)
  if (sortBrightLevels()) fd.updateNow();  // порядок уровней по порогу перед выводом
  GP.BLOCK_THIN_BEGIN();
  M_BOX(GP_CENTER, gpLabel(BRIGHT_TITLE[mydata.lng]););
  GP.HR();
  if (!veml_ok) { M_BOX(GP_LEFT, gpLabel(BRIGHT_NO_SENSOR[mydata.lng]);); }
  M_BOX(GP_LEFT, gpLabel(BRIGHT_NOW[mydata.lng]); GP.LABEL(" ", "blvl"); gpLabel("—"); GP.LABEL(" ", "bpct"); gpLabel("%"););
  GP.HR();
  M_BOX(GP_LEFT, gpLabel(BRIGHT_AUTO[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("br_auto", mydata.bright_auto, GP_BLUE);););
  M_BOX(GP_LEFT, gpLabel(BRIGHT_MANUAL[mydata.lng]); M_BOX(GP_RIGHT, gpSlider("br_man", mydata.bright_manual, 0, 100, 1, 0, GP_BLUE);););
  GP.HR();
  M_BOX(GP_CENTER, gpLabel(BRIGHT_LEVELS_LABEL[mydata.lng]););
  levelRows("bl", "bp", "brm", "br_add", mydata.bright_lux, mydata.bright_pct, mydata.bright_levels);
  M_BOX(GP_LEFT, gpLabel(BRIGHT_HYST[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("br_hyst", mydata.bright_hyst, 0, 50, 1, 0, GP_BLUE, "50px", 0);););
  GP.BLOCK_END();


  }
  M_BOX(GP_CENTER, GP.BUTTON_MINI_LINK("/logout", WEB_LOGOUT_BUTTON[mydata.lng], GP_RED, "100px"););
  GP.BUILD_END();
}

void action(GyverPortal& ui) {
  curReqAuth = sessionValid();

  // скачивание и загрузка файлов (setting.dat с паролями!) — только после входа
  if (ui.download()) {
    if (curReqAuth && LittleFS.exists(ui.uri())) ui.sendFile(ui.uri());
    else ui.server.send(curReqAuth ? 404 : 403);
    return;
  }
  if (ui.upload() || ui.uploadEnd() || ui.uploadAbort()) return;   // загрузка файлов в LittleFS отключена

  if (ui.uri("/logout")) {
    sessionDrop();
    curReqAuth = false;
  }

  if (ui.form("/login")) {
    String pass = ui.arg("login_pass");
    pass.trim();
    bool blocked = (int32_t)(webLoginBlockUntil - millis()) > 0;
    if (!blocked && pass.length() && pass == String(webPass)) {
      sessionCreate();
      curReqAuth = true;
      webLoginFails = 0;
      log_add('I', "Web login OK from %s", ui.server.client().remoteIP().toString().c_str());
    } else {
      if (!blocked && ++webLoginFails >= 5) {   // 5 ошибок подряд — пауза 30 с
        webLoginFails = 0;
        webLoginBlockUntil = millis() + 30000UL;
      }
      log_add('W', "Web login rejected from %s%s", ui.server.client().remoteIP().toString().c_str(), blocked ? " (blocked)" : "");
    }
    return;
  }

  if (!curReqAuth) return;
  
  if (ui.form("/change_pass")) {
    String oldPass = ui.getString("web_old_pass");
    String newPass = ui.getString("web_new_pass");
    oldPass.trim();
    newPass.trim();
    if (oldPass == String(webPass) && newPass.length() > 0 && newPass.length() <= 31) {
      newPass.toCharArray(webPass, sizeof(webPass));
      strcpy(mydata.webPass, webPass);
      fd.updateNow();
      ArduinoOTA.setPassword(webPass);   // он же — пароль прошивки по сети
      log_add('I', "Web password changed");
    } else {
      log_add('W', "Web password change rejected (newlen=%d)", newPass.length());
    }
    return;
  }
  
  if (ui.click()) {
    if (ui.click("rst")) {
      fd.updateNow();   // настройки пишутся с задержкой — сохранить перед перезагрузкой
      ESP.restart();
    }
    if (ui.click("sntp_btn")) ntp_request = true;   // синхронизирует networkTask
    if (ui.click("op_btn")) owm_request = true;   // запрос в networkTask: строки погоды пишет только он
    if (ui.click("scan_btn")) {
      // в списке на странице — имена без запятых и HTML-разметки, при выборе берётся настоящее имя
      WiFI_List = "";
      scan_count = 0;
      int n = WiFi.scanNetworks();
      for (int i = 0; i < n && scan_count < SCAN_MAX; ++i) {
        String s = WiFi.SSID(i);
        if (!s.length()) continue;
        scan_ssids[scan_count] = s;
        char shown[33];
        strlcpy(shown, s.c_str(), sizeof(shown));
        cleanName(shown);
        if (scan_count) WiFI_List += ",";
        WiFI_List += shown;
        scan_count++;
      }
      WiFi.scanDelete();
    }
    if (ui.click("narod_btn")) narod_request = true;  // опрос в networkTask, страница не ждёт ответа
    if (ui.click("wifi_btn")) {
      // сохранить и перезагрузиться: при загрузке часы подключатся к сети, а если не выйдет —
      // снова поднимут точку доступа (раньше при неверном пароле часы оставались без сети и без точки)
      mydata.ap_mode = false;
      fd.updateNow();
      delay(100);
      ESP.restart();
    }
    if (ui.click("wifi_forget")) {
      forgetWiFi();
      ESP.restart();
    }

    // длина буфера обязательна: без неё clickStr копирует строку из формы без ограничения (переполнение)
    // длина буфера обязательна: без неё clickStr копирует строку из формы без ограничения (переполнение).
    // GyverPortal сам оставляет место под завершающий 0, поэтому передаётся полный sizeof
    if (ui.clickStr("ntp", mydata.NTPserver, sizeof(mydata.NTPserver))) ntp_request = true;
    if (ui.clickStr("lg", mydata.ssid, sizeof(mydata.ssid)));
    if (ui.clickStr("ps", mydata.wifi_pass, sizeof(mydata.wifi_pass)));
    if (ui.clickStr("ap", mydata.owMapApiKey, sizeof(mydata.owMapApiKey))) owm_request = true;
    if (ui.clickStr("ct", mydata.owCity, sizeof(mydata.owCity))) owm_request = true;
    if (ui.clickStr("api_narod", mydata.NarodmoonApi, sizeof(mydata.NarodmoonApi))) narod_request = true;
    if (ui.clickStr("id_narod", mydata.NarodmoonID, sizeof(mydata.NarodmoonID))) narod_request = true;
    if (ui.click("WiFi_List_Select")) {
      ui.copyInt("WiFi_List_Select", scan_list_idx);
      if (scan_list_idx < scan_count) strlcpy(mydata.ssid, scan_ssids[scan_list_idx].c_str(), sizeof(mydata.ssid));
    }
  if (ui.click("timeZone")) {
    int new_gmt = constrain(ui.getInt("timeZone") - 12, -12, 12);
    // сразу сдвинуть час (с переходом через полночь), точное время и дату даст NTP
    hour = ((hour + new_gmt - mydata.GMT) % 24 + 24) % 24;
    mydata.GMT = new_gmt;
    ntp_request = true;   // networkTask выставит новое смещение и синхронизирует время
  }
    clickClamp("lng", mydata.lng, 0, 1);
    if (ui.clickInt("seconds_switch", mydata.seconds_switch)) {};
    if (ui.clickInt("auto_show_switch", mydata.autoshow_switch));
    if (ui.clickInt("ws2812_enable", mydata.ws2812_enable));
    clickClamp("ws2812_anim", mydata.ws2812_anim, 0, 19);
    clickClamp("ws2812_random_sec", mydata.ws2812_random_sec, 1, 255);
    if (ui.clickInt("veml_enable", mydata.veml_enable));
    //******** Яркость подсветки WS2812 ********
    if (ui.click("led_man")) {
      mydata.led_manual = constrain(ui.getInt("led_man"), 0, 100);
      if (mydata.veml_enable && veml_ok) startLedPreview(mydata.led_manual);
    }
    if (ui.click("l_hyst")) mydata.led_hyst = constrain(ui.getInt("l_hyst"), 0, 50);
    {
      int p = levelActions("ll", "lp", "lrm", "l_add", mydata.led_lux, mydata.led_pct, mydata.led_levels, led_level);
      if (p >= 0) startLedPreview(p);   // 3 с показать выбранную яркость
    }
  if (ui.clickInt("ntp_sync_enable", mydata.ntp_sync_enable)) ntp_request = true;           // перезапустить таймер синхронизации
  if (clickClamp("ntp_sync_interval", mydata.ntp_sync_interval, 10, 1440)) ntp_request = true;

  //******** Яркость индикаторов ********
  if (ui.clickInt("br_auto", mydata.bright_auto));
  if (ui.click("br_man")) {
    mydata.bright_manual = constrain(ui.getInt("br_man"), 0, 100);
    if (mydata.bright_auto && veml_ok) startBrightPreview(mydata.bright_manual);
  }
  if (ui.click("br_hyst")) mydata.bright_hyst = constrain(ui.getInt("br_hyst"), 0, 50);
  {
    int p = levelActions("bl", "bp", "brm", "br_add", mydata.bright_lux, mydata.bright_pct, mydata.bright_levels, bright_level);
    if (p >= 0) startBrightPreview(p);   // 3 с показать выбранную яркость
  }
  clickClamp("anim_change", mydata.anim_change, 0, 3);
  if (ui.clickInt("anim_by_mode", mydata.anim_by_mode));
  clickClamp("anim_time_mode", mydata.anim_time_mode, 0, 19);
  clickClamp("anim_data_mode", mydata.anim_data_mode, 0, 19);
  clickClamp("anim_change_sec", mydata.anim_change_sec, 1, 255);
  clickClamp("animdots", mydata.animdots, 0, 12);
#if defined(IV_13) || defined(IV_20)
  clickClamp("iv13_dots_anim", mydata.iv13_dots_anim, 0, 2);
  if (ui.clickInt("dots_switch", mydata.dots_switch));
#endif
    clickClamp("autoshow_sec", mydata.autoshow_min, 5, 255);
    for (byte i = 0; i < mydata.autoshow_slots; i++) {
      char buf[16];
      snprintf(buf, sizeof(buf), "sa%d", i);
      clickClamp(buf, mydata.autoshow_select[i + 1], 0, (long)sizeof(autoshow_value_map) - 1);
      snprintf(buf, sizeof(buf), "se%d", i);
      clickClamp(buf, mydata.autoshow_select_sec[i + 1], 1, 255);
      snprintf(buf, sizeof(buf), "rm%d", i);
      if (ui.click(buf)) {
        byte slot = i + 1;
        for (byte j = slot; j < mydata.autoshow_slots; j++) {
          mydata.autoshow_select[j] = mydata.autoshow_select[j + 1];
          mydata.autoshow_select_sec[j] = mydata.autoshow_select_sec[j + 1];
        }
        mydata.autoshow_select[mydata.autoshow_slots] = 0;
        mydata.autoshow_select_sec[mydata.autoshow_slots] = 10;
        mydata.autoshow_slots--;
      }
    }
  if (ui.click("add_slot") && mydata.autoshow_slots < 5) {
    mydata.autoshow_slots++;
    mydata.autoshow_select[mydata.autoshow_slots] = 0;
    mydata.autoshow_select_sec[mydata.autoshow_slots] = 10;
  }
  if (ui.clickInt("offtime_enable", mydata.offtime_enable));
  clickClamp("offtime_start_h", mydata.offtime_start_h, 0, 23);
  clickClamp("offtime_start_m", mydata.offtime_start_m, 0, 59);
  clickClamp("offtime_end_h", mydata.offtime_end_h, 0, 23);
  clickClamp("offtime_end_m", mydata.offtime_end_m, 0, 59);
  //******** Будильники ********
  for (byte i = 0; i < mydata.alarm_count && i < ALARM_MAX; i++) {
    AlarmCfg& a = mydata.alarms[i];
    char id[12];
    snprintf(id, sizeof(id), "al_en%d", i);   clickClamp(id, a.enable, 0, 1);
    snprintf(id, sizeof(id), "al_h%d", i);    clickClamp(id, a.hour, 0, 23);
    snprintf(id, sizeof(id), "al_m%d", i);    clickClamp(id, a.minute, 0, 59);
    snprintf(id, sizeof(id), "al_mel%d", i);  clickClamp(id, a.melody, 0, MELODY_COUNT - 1);
    snprintf(id, sizeof(id), "al_dur%d", i);  clickClamp(id, a.duration, 5, 120);
    snprintf(id, sizeof(id), "al_vol%d", i);  clickClamp(id, a.volume, 0, 100);
    for (byte d = 0; d < 7; d++) {
      snprintf(id, sizeof(id), "al_d%d_%d", i, d);
      if (ui.click(id)) {
        if (ui.getInt(id)) a.days |= (1 << d);
        else a.days &= ~(1 << d);
      }
    }
    snprintf(id, sizeof(id), "al_t%d", i);   // одна кнопка: старт / стоп
    if (ui.click(id)) alarm_test_cmd = (alarm_state == ALARM_PLAYING && alarm_active == i) ? 0xFF : i + 1;
    snprintf(id, sizeof(id), "al_rm%d", i);
    if (ui.click(id)) {
      if (alarm_state == ALARM_PLAYING && alarm_active == i) alarm_test_cmd = 0xFF;
      for (byte j = i; j + 1 < mydata.alarm_count; j++) mydata.alarms[j] = mydata.alarms[j + 1];
      mydata.alarm_count--;
      break;
    }
  }
  if (ui.click("al_add") && mydata.alarm_count < ALARM_MAX) {
    alarmDefaults(mydata.alarms[mydata.alarm_count]);
    mydata.alarm_count++;
  }
  if (ui.click("buzzer_test")) buzzer_test_cmd = buzzer_testing ? 2 : 1;
  if (ui.click("log_verbose")) {
    log_verbose = ui.getBool("log_verbose");
    log_add('I', "Verbose log %s", log_verbose ? "on" : "off");
  }
  if (ui.click("log_clear")) log_clear();
  if (ui.click("repart_arm")) repart_armed_ms = millis();
  if (ui.click("repart_go") && repart_armed_ms && millis() - repart_armed_ms < 60000UL) {
    repart_armed_ms = 0;
    repart_request = true;   // выполняет loop1 после ответа браузеру
  }
  if (ui.clickSub("fsdel/")) {   // удалить файл LittleFS со вкладки «Инфо» (кроме настроек)
    int i = ui.clickNameSub(1).toInt();
    fsCount = 0;
    fsCollect("/");
    if (i >= 0 && i < fsCount && fsNames[i] != "/setting.dat") {
      bool ok = LittleFS.remove(fsNames[i]);
      log_add(ok ? 'I' : 'W', "LittleFS remove %s: %s", fsNames[i].c_str(), ok ? "OK" : "failed");
    }
  }
  if (ui.clickInt("reboot_enable", mydata.reboot_enable));
  clickClamp("reboot_hour", mydata.reboot_hour, 0, 23);
  clickClamp("reboot_min", mydata.reboot_minute, 0, 59);
  if (ui.clickInt("buzzer_enable", mydata.buzzer_enable));
  clickClamp("buzzer_melody", mydata.buzzer_melody_idx, 0, BUZZER_MELODY_COUNT - 1);
  if (ui.click("buzzer_interval")) mydata.buzzer_interval = buzzerIdxToInterval(ui.getInt("buzzer_interval"));
  clickClamp("buzzer_duration", mydata.buzzer_duration, 50, 2000);
  clickClamp("buzzer_volume", mydata.buzzer_volume, 0, 100);
    fd.update();   // запись во флеш через несколько секунд (fd.tick в loop1), а не на каждый шаг ползунка
  }
  if (ui.update()) {
    if (ui.update("lg")) ui.answer(mydata.ssid);
    if (ui.update("btc")) ui.answer(pricebtc);
    if (ui.update("eth")) ui.answer(priceeth);
    if (ui.update("usdrub")) ui.answer(usdRubRate);
    if (ui.update("lux")) ui.answer(vemllux);
    if (ui.update("optemp")) ui.answer(optemperature);
    if (ui.update("ophum")) ui.answer(ophumidity);
    if (ui.update("oppres")) ui.answer(oppressure);
    for (byte i = 0; i < NAROD_MAX; i++) {
      char id[8];
      snprintf(id, sizeof(id), "nrd%d", i);
      if (ui.update(id)) {
        xSemaphoreTake(srcMutex, portMAX_DELAY);
        String v = i < narod_count ? narodWebValue(narod_sensors[i]) : String("");
        xSemaphoreGive(srcMutex);
        ui.answer(v);
      }
    }
    if (ui.update("blvl")) ui.answer(bright_level + 1);
    if (ui.update("bpct")) ui.answer(bright_target_pct);
    if (ui.update("llvl")) ui.answer(led_level + 1);
    if (ui.update("lpct")) ui.answer(led_target_pct);
    if (ui.update("altst")) {
      String js;
      for (byte i = 0; i < mydata.alarm_count && i < ALARM_MAX; i++) {
        char id[12];
        snprintf(id, sizeof(id), "al_t%d", i);
        js += testButtonJs(id, (alarm_state == ALARM_PLAYING && alarm_active == i) || alarm_test_cmd == i + 1);
      }
      ui.answer(js.length() ? js : String(";"));
    }
    if (ui.update("bztst")) ui.answer(testButtonJs("buzzer_test", buzzer_testing || buzzer_test_cmd == 1));
  }
}
