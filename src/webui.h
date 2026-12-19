#include <lang.h>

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
      GP.LABEL(nm);
      snprintf(nm, sizeof(nm), "%s%d", pLux, i);
      GP.NUMBER(nm, "", lux[i], "70px", i == 0);
      snprintf(nm, sizeof(nm), "%s%d", pPct, i);
      GP.SLIDER(nm, pct[i], 0, 100, 1, 0, GP_BLUE);
      if (i > 0 && n > 2) {
        snprintf(nm, sizeof(nm), "%s%d", pRm, i);
        GP.BUTTON_MINI(nm, "X", "", GP_RED, "20px", 0, 1);
      }
    );
  }
  if (n < BRIGHT_MAX_LEVELS) {
    GP.BUTTON_MINI(addId, BRIGHT_ADD[mydata.lng], "", GP_BLUE, "90px", 0, 1);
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

void build() {
  GP.BUILD_BEGIN(500);
  GP.THEME(GP_DARK);
GP.TAG_RAW(F("style"), F("label,input,select,button{font-size:16px!important;}.thinText{font-size:16px!important;}"));
GP.THEME(GP_DARK);
  GP.TITLE(DEVICE_NAME[mydata.lng]);
  GP.PAGE_TITLE(PAGE_TITLE[mydata.lng]);
  GP.HR();
  GP.UPDATE("btc,eth,usdrub,lux,optemp,ophum,oppres,nrd0,nrd1,nrd2,nrd3,nrd4,nrd5,nrd6,nrd7,blvl,bpct,llvl,lpct");
  if (ui.uri("/logout")) {
    webAuthOk = false;
  }

  if (!webAuthOk) {
    GP.BLOCK_THIN_BEGIN();
    GP.FORM_BEGIN("/login");
    M_BOX(GP_CENTER, GP.LABEL(WEB_LOGIN_TITLE[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(WEB_LOGIN_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, GP.PASS("login_pass", "Password", "", "100%", 31, "", false, true);););
    GP.BREAK();
    M_BOX(GP_CENTER, GP.SUBMIT_MINI(WEB_LOGIN_BUTTON[mydata.lng], GP_BLUE););
    GP.FORM_END();
    GP.BLOCK_END();
    GP.BUILD_END();
    return;
  }

  GP.NAV_TABS_LINKS("/,/setting,/info,/firmware,/readme", TAB_LINKS_NAMES[mydata.lng], GP_BLUE);

  if (ui.uri("/setting")) {
    GP.FORM_BEGIN("/setting");

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL(SETTING_TIME_NAME[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(SETTING_NTP_NAME[mydata.lng]); M_BOX(GP_RIGHT, GP.TEXT("ntp", "Ntp", mydata.NTPserver, "100%");););
    M_BOX(GP_LEFT, GP.LABEL(SETTING_TIMEZONE_NAME[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("timeZone", SETTING_TIMEZONE_GMT, mydata.GMT + 12, 0);););
    M_BOX(GP_CENTER, GP.BUTTON_MINI("sntp_btn", SETTING_NTP_SYNC_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
    
  M_BOX(GP_LEFT, GP.LABEL(SETTING_NTP_PERIODIC[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("ntp_sync_enable", mydata.ntp_sync_enable, GP_BLUE);););
  M_BOX(GP_LEFT, GP.LABEL(SETTING_NTP_PERIODIC_LABEL[mydata.lng]); M_BOX(GP_RIGHT, GP.SPINNER("ntp_sync_interval", mydata.ntp_sync_interval, 10, 1440, 10, 0, GP_BLUE, "50px", 0);););
GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL(SETTING_NETWORK_CONNECTION[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, GP.BUTTON_MINI("scan_btn", SETTING_NETWORK_SCAN_BTN[mydata.lng], "", GP_BLUE, "", 0, 1); M_BOX(GP_RIGHT, GP.SELECT("WiFi_List_Select", WiFI_List, scan_list_idx, 0, 0, 1);););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(SETTING_NETWORK_WIFI_NAME[mydata.lng]); M_BOX(GP_RIGHT, GP.TEXT("lg", "Login", mydata.ssid, "100%");););
    M_BOX(GP_LEFT, GP.LABEL(SETTING_NETWORK_WIFI_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, GP.TEXT("ps", "Password", mydata.wifi_pass, "100%", sizeof(mydata.wifi_pass) - 1);));
    GP.BREAK();
    M_BOX(GP_CENTER, GP.BUTTON_MINI("wifi_btn", SETTING_WIFI_CONNECT_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
  GP.BREAK();
  M_BOX(GP_CENTER, GP.BUTTON_MINI("wifi_forget", SETTING_WIFI_FORGET_BTN[mydata.lng], "", GP_RED, "", 0, 1););
GP.BLOCK_END();
  GP.FORM_END();

  GP.FORM_BEGIN("/change_pass");
  GP.BLOCK_THIN_BEGIN();
  M_BOX(GP_CENTER, GP.LABEL(SETTING_WEB_AUTH_NAME[mydata.lng]););
  GP.HR();
  M_BOX(GP_LEFT, GP.LABEL(SETTING_WEB_AUTH_OLD_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, GP.PASS("web_old_pass", "Old password", "", "100%", 31, "", false, false);););
  M_BOX(GP_LEFT, GP.LABEL(SETTING_WEB_AUTH_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, GP.PASS("web_new_pass", "New password", "", "100%", 31, "", false, false);););
  GP.BREAK();
  M_BOX(GP_CENTER, GP.SUBMIT(SETTING_WEB_AUTH_SAVE_BTN[mydata.lng], GP_BLUE););
  GP.BLOCK_END();
  GP.FORM_END();

  GP.FORM_BEGIN("/setting");
  GP.BLOCK_THIN_BEGIN();
M_BOX(GP_CENTER, GP.LABEL(F("<a href=\"https://openweathermap.org\" target=\"_blank\">OpenWeatherMap.org</a>"), "", GP_DEFAULT, 0, 1););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(SETTING_OP_APIKEY[mydata.lng]); M_BOX(GP_RIGHT, GP.TEXT("ap", "ApiKey", mydata.owMapApiKey, "100%");););
    M_BOX(GP_LEFT, GP.LABEL(SETTING_OP_CITY[mydata.lng]); M_BOX(GP_RIGHT, GP.TEXT("ct", "City", mydata.owCity, "100%");););
    GP.BREAK();
    M_BOX(GP_CENTER, GP.BUTTON_MINI("op_btn", SETTING_OP_SYNC_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL(SETTING_NAROD_NAME[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(SETTING_NAROD_APIKEY[mydata.lng]); M_BOX(GP_RIGHT, GP.TEXT("api_narod", "ApiKey", mydata.NarodmoonApi, "100%");););
    M_BOX(GP_LEFT, GP.LABEL(SETTING_NAROD_ID[mydata.lng]); M_BOX(GP_RIGHT, GP.TEXT("id_narod", "ID", mydata.NarodmoonID, "45%", 4);););
    GP.BREAK();
    M_BOX(GP_CENTER, GP.LABEL(SETTING_NAROD_SENSORS_LABEL[mydata.lng]););
    GP.HR();
    if (!mydata.NarodmoonApi[0] || !mydata.NarodmoonID[0]) {
      M_BOX(GP_CENTER, GP.LABEL(NAROD_NOT_SET[mydata.lng]););
    } else {
      // датчики найдены автоматически (narodmonUpdate), вид определён по коду type / единице
      xSemaphoreTake(srcMutex, portMAX_DELAY);
      if (narod_dev_name[0]) { M_BOX(GP_CENTER, GP.LABEL(narod_dev_name);); }
      if (narod_status[0]) { M_BOX(GP_CENTER, GP.LABEL(narod_status, "", GP_RED);); }
      else if (!narod_count) { M_BOX(GP_CENTER, GP.LABEL(NAROD_NONE[mydata.lng]);); }
      narodTable(false);
      xSemaphoreGive(srcMutex);
    }
    M_BOX(GP_CENTER, GP.BUTTON_MINI("narod_btn", SETTING_NAROD_SYNC_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_LEFT, GP.LABEL(SETTING_LANGUAGE[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("lng", SETTING_LANGUAGE_ARRAY, mydata.lng, 0, 0, 1);); GP.BREAK(););
    M_BOX(GP_LEFT, GP.LABEL(DISPLAY_SECONDS_SWITCH[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("seconds_switch", mydata.seconds_switch, GP_BLUE);););
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL(REBOOT_LABEL[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(REBOOT_ENABLE[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("reboot_enable", mydata.reboot_enable, GP_BLUE);););
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(REBOOT_TIME[mydata.lng]);
      GP.SPINNER("reboot_hour", mydata.reboot_hour, 0, 23, 1, 0, GP_BLUE, "40px", 0);
      GP.LABEL(":");
      GP.SPINNER("reboot_min", mydata.reboot_minute, 0, 59, 1, 0, GP_BLUE, "40px", 0);
    );
    GP.BREAK();
    GP.BLOCK_END();

    GP.BUTTON_MINI("rst", SETTING_RESTART_BTN[mydata.lng], "", GP_BLUE, "", 0, 1);
    GP.FORM_END();

  } else if (ui.uri("/info")) {
    GP.BLOCK_THIN_BEGIN();
    GP.SYSTEM_INFO("1.0");
    GP.BLOCK_END();

  } else if (ui.uri("/firmware")) {
    GP.BLOCK_THIN_BEGIN();
    GP.OTA_FIRMWARE("OTA firmware", GP_BLUE);
    GP.OTA_FILESYSTEM("OTA filesystem", GP_BLUE);
    GP.FILE_UPLOAD("file_upload", "Upload file");
    GP.BLOCK_END();

  } else if (ui.uri("/readme")) {
    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL("README.md"););
    GP.HR();
    if (WiFi.status() == WL_CONNECTED && (readmeCache.length() == 0 || millis() - readmeFetchTime > 300000)) {
      readmeCache = httpGETRequest("https://raw.githubusercontent.com/lvs-vladimir/in14_in18_nixie_clock_esp32/main/README.md");
      if (readmeCache.length() == 0) readmeCache = "Failed to fetch README from GitHub";
      else readmeFetchTime = millis();
    }
    GP.LABEL(readmeCache, "", GP_DEFAULT, 12, false, true);
    GP.BLOCK_END();

  } else {
    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL("CoinGecko"););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL("BTC:"); GP.LABEL(" ", "btc"); GP.LABEL("$"); GP.BREAK(););
    M_BOX(GP_LEFT, GP.LABEL("ETH:"); GP.LABEL(" ", "eth"); GP.LABEL("$"); GP.BREAK(););
    M_BOX(GP_LEFT, GP.LABEL("USD/RUB:"); GP.LABEL(" ", "usdrub"); GP.BREAK(););
    GP.BLOCK_END();

    if (optemperature != 0) {
      GP.BLOCK_THIN_BEGIN();
      M_BOX(GP_CENTER, GP.LABEL(String("OpenWeatherMap: ") + mydata.owCity););
      GP.HR();
      M_BOX(GP_LEFT, GP.LABEL("Temperature:"); GP.LABEL(" ", "optemp"); GP.LABEL("C"); GP.BREAK(););
      M_BOX(GP_LEFT, GP.LABEL("Humidity:"); GP.LABEL(" ", "ophum"); GP.LABEL("%"); GP.BREAK(););
      M_BOX(GP_LEFT, GP.LABEL("Pressure:"); GP.LABEL(" ", "oppres"); GP.LABEL("hPa"); GP.BREAK(););
      GP.BLOCK_END();
    }

    if (mydata.NarodmoonApi[0] != '\0' && mydata.NarodmoonID[0] != '\0') {
      GP.BLOCK_THIN_BEGIN();
      M_BOX(GP_CENTER, GP.LABEL(F("Narodmon.ru")););
      GP.HR();
      xSemaphoreTake(srcMutex, portMAX_DELAY);
      if (narod_status[0]) { M_BOX(GP_CENTER, GP.LABEL(narod_status, "", GP_RED);); }
      narodTable(true);
      xSemaphoreGive(srcMutex);
      GP.BLOCK_END();
    }

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL(ALARM_LABEL[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(ALARM_ENABLE[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("alarm_enable", mydata.alarm_enable, GP_RED);););
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(ALARM_TIME[mydata.lng]);
      GP.SPINNER("alarm_hour", mydata.alarm_hour, 0, 23, 1, 0, GP_BLUE, "40px", 0);
      GP.LABEL(":");
      GP.SPINNER("alarm_min", mydata.alarm_minute, 0, 59, 1, 0, GP_BLUE, "40px", 0);
    );
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(ALARM_MELODY[mydata.lng]);
      GP.SELECT("alarm_melody", ALARM_MELODY_OPTIONS[mydata.lng], mydata.alarm_melody_idx, 0, 0, 1);
    );
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(ALARM_DURATION[mydata.lng]);
      M_BOX(GP_RIGHT, GP.SPINNER("alarm_duration", mydata.alarm_duration, 5, 120, 5, 0, GP_BLUE, "50px", 0););
    );
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(ALARM_VOLUME[mydata.lng]);
      M_BOX(GP_RIGHT, GP.SPINNER("alarm_volume", mydata.alarm_volume, 0, 100, 5, 0, GP_BLUE, "50px", 0););
    );
    GP.BREAK();
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL(BUZZER_LABEL[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(BUZZER_ENABLE[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("buzzer_enable", mydata.buzzer_enable, GP_BLUE);););
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(BUZZER_MELODY[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("buzzer_melody", BUZZER_MELODY_OPTIONS[mydata.lng], mydata.buzzer_melody_idx, 0, 0, 1);););
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(BUZZER_INTERVAL[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("buzzer_interval", BUZZER_INTERVAL_OPTIONS[mydata.lng], buzzerIntervalToIdx(mydata.buzzer_interval), 0, 0, 1);););
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(BUZZER_DURATION[mydata.lng]); M_BOX(GP_RIGHT, GP.SPINNER("buzzer_duration", mydata.buzzer_duration, 50, 2000, 50, 0, GP_BLUE, "60px", 0);););
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(BUZZER_VOLUME[mydata.lng]); M_BOX(GP_RIGHT, GP.SPINNER("buzzer_volume", mydata.buzzer_volume, 5, 100, 5, 0, GP_BLUE, "50px", 0);););
    GP.BREAK();
    GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL(DISPLAY_DATA_LABEL[mydata.lng]););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(DISPLAY_DATA_SHOW_SWITCH[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("auto_show_switch", mydata.autoshow_switch, GP_BLUE); GP.SPINNER("autoshow_sec", mydata.autoshow_min, 5, 255, 1, 0, GP_BLUE, "50px", 0);););
    GP.BREAK();
    for (byte i = 0; i < mydata.autoshow_slots; i++) {
      char buf[20];
      snprintf(buf, sizeof(buf), "%d:", i + 1);
      M_BOX(GP_LEFT,
        GP.LABEL(buf);
        snprintf(buf, sizeof(buf), "sa%d", i);
        GP.SELECT(buf, SensorsAutoShowSelect2, mydata.autoshow_select[i + 1], 0, 0, 1);
        M_BOX(GP_RIGHT,
          snprintf(buf, sizeof(buf), "se%d", i);
          GP.SPINNER(buf, mydata.autoshow_select_sec[i + 1], 0, 30, 1, 0, GP_BLUE, "50px", 0);
          snprintf(buf, sizeof(buf), "rm%d", i);
          GP.BUTTON_MINI(buf, "X", "", GP_RED, "20px", 0, 1);
        );
      );
      GP.BREAK();
    }
    if (mydata.autoshow_slots < 5) {
      GP.BUTTON_MINI("add_slot", ADD_SLOT_BTN[mydata.lng], "", GP_BLUE, "80px", 0, 1);
      GP.BREAK();
    }
    GP.BREAK();
M_BOX(GP_LEFT, GP.LABEL(SETTING_ANIM_NAME[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("anim_change", SETTING_ANIM_ARRAY[mydata.lng], mydata.anim_change, 0, 0, 1);););
GP.BREAK();
M_BOX(GP_LEFT, GP.LABEL(SETTING_ANIM_SEC_NAME[mydata.lng]); M_BOX(GP_RIGHT, GP.SPINNER("anim_change_sec", mydata.anim_change_sec, 3, 300, 1, 0, GP_BLUE, "60px", 0);););


GP.BREAK();
M_BOX(GP_LEFT, GP.LABEL(DISPLAY_MODE_ANIM_NAME[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("animdots", DISPLAY_MODE_ANIM_ARRAY[mydata.lng], mydata.animdots, 0, 0, 1);););
#if defined(IV_13) || defined(IV_20)
GP.BREAK();
M_BOX(GP_LEFT, GP.LABEL(DISPLAY_DOTS_ANIM_NAME[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("iv13_dots_anim", DISPLAY_DOTS_ANIM_ARRAY[mydata.lng], mydata.iv13_dots_anim, 0, 0, 1);););
GP.BREAK();
M_BOX(GP_LEFT, GP.LABEL(DISPLAY_DOTS_RANDOM_SWITCH[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("dots_switch", mydata.dots_switch, GP_BLUE);););
#endif
GP.HR();
M_BOX(GP_LEFT, GP.LABEL(DISPLAY_SECONDS_SWITCH[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("seconds_switch", mydata.seconds_switch, GP_BLUE);););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL(OFFTIME_LABEL[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("offtime_enable", mydata.offtime_enable, GP_BLUE);););
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(OFFTIME_START[mydata.lng]); M_BOX(GP_RIGHT, GP.SPINNER("offtime_start_h", mydata.offtime_start_h, 0, 23, 1, 0, GP_BLUE, "50px", 0); GP.LABEL(":"); GP.SPINNER("offtime_start_m", mydata.offtime_start_m, 0, 59, 1, 0, GP_BLUE, "50px", 0);););
    GP.BREAK();
    M_BOX(GP_LEFT, GP.LABEL(OFFTIME_END[mydata.lng]); M_BOX(GP_RIGHT, GP.SPINNER("offtime_end_h", mydata.offtime_end_h, 0, 23, 1, 0, GP_BLUE, "50px", 0); GP.LABEL(":"); GP.SPINNER("offtime_end_m", mydata.offtime_end_m, 0, 59, 1, 0, GP_BLUE, "50px", 0);););
    GP.HR();
    GP.BLOCK_END();

  GP.BLOCK_THIN_BEGIN();
  M_BOX(GP_CENTER, GP.LABEL(WS2812_LABEL[mydata.lng]););
  GP.HR();
  M_BOX(GP_LEFT, GP.LABEL(WS2812_ENABLE[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("ws2812_enable", mydata.ws2812_enable, GP_BLUE);););
  M_BOX(GP_LEFT, GP.LABEL(WS2812_ANIM[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("ws2812_anim", WS2812_ANIM_ARRAY[mydata.lng], mydata.ws2812_anim, 0, 0, 1);););
  M_BOX(GP_LEFT, GP.LABEL(WS2812_RANDOM_SEC[mydata.lng]); M_BOX(GP_RIGHT, GP.SPINNER("ws2812_random_sec", mydata.ws2812_random_sec, 1, 255, 1, 0, GP_BLUE, "60px", 0);););
  GP.HR();
  M_BOX(GP_LEFT, GP.LABEL(SETTING_ANIM_BY_MODE[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("anim_by_mode", mydata.anim_by_mode, GP_BLUE);););
  M_BOX(GP_LEFT, GP.LABEL(SETTING_ANIM_TIME_MODE[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("anim_time_mode", WS2812_ANIM_ARRAY[mydata.lng], mydata.anim_time_mode, 0, 0, 1);););
  M_BOX(GP_LEFT, GP.LABEL(SETTING_ANIM_DATA_MODE[mydata.lng]); M_BOX(GP_RIGHT, GP.SELECT("anim_data_mode", WS2812_ANIM_ARRAY[mydata.lng], mydata.anim_data_mode, 0, 0, 1);););
  GP.HR();
  GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, GP.LABEL("VEML7700"););
    GP.HR();
    M_BOX(GP_LEFT, GP.LABEL("LUX:"); GP.LABEL(" ", "lux"); GP.BREAK(););
    GP.BLOCK_END();

      // Яркость подсветки WS2812: уровни по освещённости VEML7700, как у индикаторов
  if (sortLedLevels()) fd.updateNow();
  GP.BLOCK_THIN_BEGIN();
  M_BOX(GP_CENTER, GP.LABEL(LED_TITLE[mydata.lng]););
  GP.HR();
  if (!veml_ok) { M_BOX(GP_LEFT, GP.LABEL(BRIGHT_NO_SENSOR[mydata.lng]);); }
  M_BOX(GP_LEFT, GP.LABEL(BRIGHT_NOW[mydata.lng]); GP.LABEL(" ", "llvl"); GP.LABEL("—"); GP.LABEL(" ", "lpct"); GP.LABEL("%"););
  GP.HR();
  M_BOX(GP_LEFT, GP.LABEL(BRIGHT_AUTO[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("veml_enable", mydata.veml_enable, GP_BLUE);););
  M_BOX(GP_LEFT, GP.LABEL(BRIGHT_MANUAL[mydata.lng]); M_BOX(GP_RIGHT, GP.SLIDER("led_man", mydata.led_manual, 0, 100, 1, 0, GP_BLUE);););
  GP.HR();
  M_BOX(GP_CENTER, GP.LABEL(BRIGHT_LEVELS_LABEL[mydata.lng]););
  levelRows("ll", "lp", "lrm", "l_add", mydata.led_lux, mydata.led_pct, mydata.led_levels);
  M_BOX(GP_LEFT, GP.LABEL(BRIGHT_HYST[mydata.lng]); M_BOX(GP_RIGHT, GP.SPINNER("l_hyst", mydata.led_hyst, 0, 50, 1, 0, GP_BLUE, "50px", 0);););
  GP.BLOCK_END();
  // Яркость индикаторов: уровни по освещённости VEML7700 (перенесено из прошивки NixieClock_IV13)
  if (sortBrightLevels()) fd.updateNow();  // порядок уровней по порогу перед выводом
  GP.BLOCK_THIN_BEGIN();
  M_BOX(GP_CENTER, GP.LABEL(BRIGHT_TITLE[mydata.lng]););
  GP.HR();
  if (!veml_ok) { M_BOX(GP_LEFT, GP.LABEL(BRIGHT_NO_SENSOR[mydata.lng]);); }
  M_BOX(GP_LEFT, GP.LABEL(BRIGHT_NOW[mydata.lng]); GP.LABEL(" ", "blvl"); GP.LABEL("—"); GP.LABEL(" ", "bpct"); GP.LABEL("%"););
  GP.HR();
  M_BOX(GP_LEFT, GP.LABEL(BRIGHT_AUTO[mydata.lng]); M_BOX(GP_RIGHT, GP.SWITCH("br_auto", mydata.bright_auto, GP_BLUE);););
  M_BOX(GP_LEFT, GP.LABEL(BRIGHT_MANUAL[mydata.lng]); M_BOX(GP_RIGHT, GP.SLIDER("br_man", mydata.bright_manual, 0, 100, 1, 0, GP_BLUE);););
  GP.HR();
  M_BOX(GP_CENTER, GP.LABEL(BRIGHT_LEVELS_LABEL[mydata.lng]););
  levelRows("bl", "bp", "brm", "br_add", mydata.bright_lux, mydata.bright_pct, mydata.bright_levels);
  M_BOX(GP_LEFT, GP.LABEL(BRIGHT_HYST[mydata.lng]); M_BOX(GP_RIGHT, GP.SPINNER("br_hyst", mydata.bright_hyst, 0, 50, 1, 0, GP_BLUE, "50px", 0);););
  GP.BLOCK_END();


  }
  M_BOX(GP_CENTER, GP.BUTTON_MINI_LINK("/logout", WEB_LOGOUT_BUTTON[mydata.lng], GP_RED, "100px"););
  GP.BUILD_END();
}

void action(GyverPortal& ui) {
  if (ui.form("/login")) {
    String pass = ui.arg("login_pass");
    pass.trim();
    if (pass == String(webPass)) {
      webAuthOk = true;
      log_add('I', "Web login OK with pass: %s (expected: %s)", pass.c_str(), webPass);
    } else {
      log_add('W', "Web login rejected: got=%s exp=%s", pass.c_str(), webPass);
    }
    return;
  }

  if (!webAuthOk) return;
  
  if (ui.form("/change_pass")) {
    String oldPass = ui.getString("web_old_pass");
    String newPass = ui.getString("web_new_pass");
    oldPass.trim();
    newPass.trim();
    if (oldPass == String(webPass) && newPass.length() > 0 && newPass.length() <= 31) {
      newPass.toCharArray(webPass, sizeof(webPass));
      strcpy(mydata.webPass, webPass);
      fd.updateNow();
      log_add('I', "Web password changed to: %s", webPass);
    } else {
      log_add('W', "Web password change rejected: old=%s exp=%s newlen=%d", 
              oldPass.c_str(), webPass, newPass.length());
    }
    return;
  }
  
  if (ui.click()) {
    if (ui.click("rst")) ESP.restart();
    if (ui.click("sntp_btn")) ntp_request = true;   // синхронизирует networkTask
    if (ui.click("op_btn")) {
      if (strlen(mydata.owMapApiKey) > 0 && strlen(mydata.owCity) > 0) getTemp2(0);
    }
    if (ui.click("scan_btn")) {
      WiFI_List = "";
      int n = WiFi.scanNetworks();
      for (int i = 0; i < n; ++i) {
        WiFI_List += WiFi.SSID(i);
        if (i < n - 1) WiFI_List += ",";
      }
      WiFi.scanDelete();
    }
    if (ui.click("narod_btn")) narod_request = true;  // опрос в networkTask, страница не ждёт ответа
    if (ui.click("wifi_btn")) {
      WiFi.softAPdisconnect();
      WiFi.mode(WIFI_STA);
      WiFi.begin(mydata.ssid, mydata.wifi_pass);
      mydata.ap_mode = false;
      unsigned long start = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) delay(100);
      if (WiFi.status() == WL_CONNECTED) ESP.restart();
    }
    if (ui.click("wifi_forget")) {
      forgetWiFi();
      ESP.restart();
    }

    // длина буфера обязательна: без неё clickStr копирует строку из формы без ограничения (переполнение)
    if (ui.clickStr("ntp", mydata.NTPserver, sizeof(mydata.NTPserver) - 1)) ntp_request = true;
    if (ui.clickStr("lg", mydata.ssid, sizeof(mydata.ssid) - 1));
    if (ui.clickStr("ps", mydata.wifi_pass, sizeof(mydata.wifi_pass) - 1));
    if (ui.clickStr("ap", mydata.owMapApiKey, sizeof(mydata.owMapApiKey) - 1));
    if (ui.clickStr("ct", mydata.owCity, sizeof(mydata.owCity) - 1));
    if (ui.clickStr("api_narod", mydata.NarodmoonApi, sizeof(mydata.NarodmoonApi) - 1)) narod_request = true;
    if (ui.clickStr("id_narod", mydata.NarodmoonID, sizeof(mydata.NarodmoonID) - 1)) narod_request = true;
    if (ui.click("WiFi_List_Select")) {
      ui.copyInt("WiFi_List_Select", scan_list_idx);
      strlcpy(mydata.ssid, GPlistIdx(WiFI_List, scan_list_idx).c_str(), sizeof(mydata.ssid));
    }
  if (ui.click("timeZone")) {
    int8_t new_gmt = ui.getInt("timeZone") - 12;
    hour += new_gmt - mydata.GMT;
    mydata.GMT = new_gmt;
    if (ntpMutex) xSemaphoreTake(ntpMutex, portMAX_DELAY);
    timeClient.setTimeOffset(3600 * mydata.GMT);
    if (ntpMutex) xSemaphoreGive(ntpMutex);
  }
    if (ui.click("lng")) {
      mydata.lng = ui.getInt("lng");
    }
    if (ui.clickInt("seconds_switch", mydata.seconds_switch)) {};
    if (ui.clickInt("auto_show_switch", mydata.autoshow_switch));
    if (ui.clickInt("ws2812_enable", mydata.ws2812_enable));
    if (ui.clickInt("ws2812_anim", mydata.ws2812_anim));
    if (ui.clickInt("ws2812_random_sec", mydata.ws2812_random_sec));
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
  if (ui.clickInt("ntp_sync_enable", mydata.ntp_sync_enable));
  if (ui.clickInt("ntp_sync_interval", mydata.ntp_sync_interval));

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
    if (ui.clickInt("anim_change", mydata.anim_change));
  if (ui.clickInt("anim_by_mode", mydata.anim_by_mode));
  if (ui.clickInt("anim_time_mode", mydata.anim_time_mode));
  if (ui.clickInt("anim_data_mode", mydata.anim_data_mode));
  if (ui.clickInt("anim_change_sec", mydata.anim_change_sec));
  if (ui.clickInt("animdots", mydata.animdots));
#if defined(IV_13) || defined(IV_20)
  if (ui.clickInt("iv13_dots_anim", mydata.iv13_dots_anim));
  if (ui.clickInt("dots_switch", mydata.dots_switch));
#endif
    if (ui.clickInt("autoshow_sec", mydata.autoshow_min));
    for (byte i = 0; i < mydata.autoshow_slots; i++) {
      char buf[16];
      snprintf(buf, sizeof(buf), "sa%d", i);
      if (ui.click(buf)) mydata.autoshow_select[i + 1] = ui.getInt(buf);
      snprintf(buf, sizeof(buf), "se%d", i);
      if (ui.click(buf)) mydata.autoshow_select_sec[i + 1] = ui.getInt(buf);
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
  if (ui.clickInt("offtime_start_h", mydata.offtime_start_h));
  if (ui.clickInt("offtime_start_m", mydata.offtime_start_m));
  if (ui.clickInt("offtime_end_h", mydata.offtime_end_h));
  if (ui.clickInt("offtime_end_m", mydata.offtime_end_m));
  if (ui.clickInt("alarm_enable", mydata.alarm_enable));
  if (ui.clickInt("alarm_hour", mydata.alarm_hour));
  if (ui.clickInt("alarm_min", mydata.alarm_minute));
  if (ui.click("alarm_melody")) mydata.alarm_melody_idx = ui.getInt("alarm_melody");
  if (ui.clickInt("alarm_duration", mydata.alarm_duration));
  if (ui.clickInt("alarm_volume", mydata.alarm_volume));
  if (ui.clickInt("reboot_enable", mydata.reboot_enable));
  if (ui.clickInt("reboot_hour", mydata.reboot_hour));
  if (ui.clickInt("reboot_min", mydata.reboot_minute));
  if (ui.clickInt("buzzer_enable", mydata.buzzer_enable));
  if (ui.click("buzzer_melody")) mydata.buzzer_melody_idx = ui.getInt("buzzer_melody");
  if (ui.click("buzzer_interval")) mydata.buzzer_interval = buzzerIdxToInterval(ui.getInt("buzzer_interval"));
  if (ui.clickInt("buzzer_duration", mydata.buzzer_duration));
  if (ui.clickInt("buzzer_volume", mydata.buzzer_volume));
    fd.updateNow();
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
  }
}
