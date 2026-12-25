// Веб-сервер: вход и сессии, прошивка через браузер, данные журнала (/logdata)
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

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
#ifndef NO_CLOUD
  // запрос пришёл через сервер управления (cloud.h: задача часов сама соединяется с 127.0.0.1) — владелец
  // уже вошёл в панель сервера; из сети адрес 127.0.0.1 подставить нельзя
  if (ui.server.client().remoteIP() == IPAddress(127, 0, 0, 1)) return true;
#endif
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
    settingsWriteNow();   // сохранить отложенные изменения настроек до перезагрузки
    if (Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) log_add('I', "Web OTA firmware start");
    else log_add('W', "Web OTA begin failed: %s", Update.errorString());
    return;
  }
  if (!webOtaAllowed) return;
  if (u.status == UPLOAD_FILE_WRITE) {
    if (!Update.hasError()) Update.write(u.buf, u.currentSize);
    esp_task_wdt_reset();   // загрузка идёт внутри loop1 дольше сторожевого таймера (loop1.h)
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
