// Вкладка «Инфо»: сеть, память, файлы LittleFS, разметка флеша, система, версия
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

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
    infoRow("SSID", WiFi.SSID() + (wifiCurNet == 1 ? " (backup)" : wifiCurNet == 0 && mydata.ssid2[0] ? " (main)" : ""));
    infoRow("Local IP", WiFi.localIP().toString());
    infoRow("Gateway", WiFi.gatewayIP().toString());
    snprintf(b, sizeof(b), "%d dBm", WiFi.RSSI());
    infoRow("RSSI", b);
  }
  if (m != WIFI_STA) infoRow("AP IP", WiFi.softAPIP().toString());
  infoRow("mDNS", String(YOUR_HOSTNAME) + ".local");
  {
    char w[72];
    if (wifiDownSince) snprintf(w, sizeof(w), "no network for %lu s", (unsigned long)((millis() - wifiDownSince) / 1000));
    else if (wifiOutages) snprintf(w, sizeof(w), "%lu since boot, last %lu s", (unsigned long)wifiOutages, (unsigned long)wifiLastOutageS);
    else snprintf(w, sizeof(w), "none since boot");
    infoRow("WiFi outages", w);
  }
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
