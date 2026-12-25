// Страницы веб-интерфейса (build)
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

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
  // опрос значений — только после входа: на странице входа часы на него не отвечают, и страница через
  // пару секунд показывала «Device offline!»
  if (curReqAuth) GP.UPDATE("btc,eth,usdrub,lux,optemp,ophum,oppres,nrd0,nrd1,nrd2,nrd3,nrd4,nrd5,nrd6,nrd7,blvl,bpct,llvl,lpct,altst,bztst"
#if !defined(NO_CLOUD) && !defined(CLOUD_HIDE_UI)
            ",cldst"
#endif
#ifdef CATHODE_CLEAN
            ",cctst"
#endif
  );
  if (!curReqAuth) {
    GP.BLOCK_THIN_BEGIN();
    GP.FORM_BEGIN("/login");
    M_BOX(GP_CENTER, gpLabel(WEB_LOGIN_TITLE[mydata.lng]););
    GP.HR();
    // своё поле вместо GP.PASS с глазом: у того значок стоит в строке за полем, при нажатии поле теряет фокус,
    // рамка пропадает, значок перескакивает на строку ниже — и нажатие приходится мимо него.
    // Здесь значок поверх поля, нажатие фокус не забирает, вид меняется (перечёркнутый глаз — пароль скрыт)
    M_BOX(GP_LEFT, gpLabel(WEB_LOGIN_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT,
      GP.SEND(F("<div style='position:relative;display:inline-block;width:100%;max-width:200px;margin:6px 4px;vertical-align:middle'><input type='password' name='login_pass' id='login_pass' placeholder='Password' maxlength=31 autocomplete='current-password' style='width:100%;max-width:none;margin:0;padding-right:42px'><span id='lpEye' onmousedown='event.preventDefault()' onclick='lpEye()' title='"));
      GP.SEND(WEB_LOGIN_SHOW_PASS[mydata.lng]);
      GP.SEND(F("' style='position:absolute;right:9px;top:50%;transform:translateY(-50%);cursor:pointer;color:#888;line-height:0'><svg width='24' height='24' viewBox='0 0 24 24' fill='currentColor'><path d='M12 5C7 5 2.7 8.1 1 12c1.7 3.9 6 7 11 7s9.3-3.1 11-7c-1.7-3.9-6-7-11-7zm0 11.5a4.5 4.5 0 1 1 0-9 4.5 4.5 0 0 1 0 9zm0-7a2.5 2.5 0 1 0 0 5 2.5 2.5 0 0 0 0-5z'/><path id='lpSlash' d='M3 3l18 18' stroke='currentColor' stroke-width='2.2' stroke-linecap='round'/></svg></span></div><script>function lpEye(){var i=document.getElementById('login_pass'),e=document.getElementById('lpEye'),s=i.type=='password';i.type=s?'text':'password';e.style.color=s?'#bbb':'#888';document.getElementById('lpSlash').style.display=s?'none':'';}</script>"));
    ););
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
    M_BOX(GP_LEFT, gpLabel(SETTING_TIMEZONE_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("timeZone", TZ_NAMES[mydata.lng], mydata.tz_idx, 0);););
    M_BOX(GP_CENTER, gpButtonMini("sntp_btn", SETTING_NTP_SYNC_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
    
  M_BOX(GP_LEFT, gpLabel(SETTING_NTP_PERIODIC[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("ntp_sync_enable", mydata.ntp_sync_enable, GP_BLUE);););
  M_BOX(GP_LEFT, gpLabel(SETTING_NTP_PERIODIC_LABEL[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("ntp_sync_interval", mydata.ntp_sync_interval, 10, 1440, 10, 0, GP_BLUE, "50px", 0);););
GP.BLOCK_END();

    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(SETTING_NETWORK_CONNECTION[mydata.lng]););
    GP.HR();
    M_BOX(GP_CENTER, gpButtonMini("scan_btn", SETTING_NETWORK_SCAN_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
    GP.HR();
    M_BOX(GP_CENTER, gpLabel(SETTING_WIFI_MAIN[mydata.lng]););
    M_BOX(GP_LEFT, gpLabel(SETTING_WIFI_PICK[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("WiFi_List_Select", WiFI_List, scan_list_idx, 0, 0, 1);););
    M_BOX(GP_LEFT, gpLabel(SETTING_NETWORK_WIFI_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpText("lg", "Login", mydata.ssid, "100%");););
    M_BOX(GP_LEFT, gpLabel(SETTING_NETWORK_WIFI_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, gpText("ps", "Password", mydata.wifi_pass, "100%", sizeof(mydata.wifi_pass) - 1);));
    GP.HR();
    M_BOX(GP_CENTER, gpLabel(SETTING_WIFI_BACKUP[mydata.lng]););
    M_BOX(GP_LEFT, gpLabel(SETTING_WIFI_PICK[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("WiFi_List_Select2", WiFI_List, scan_list_idx2, 0, 0, 1);););
    M_BOX(GP_LEFT, gpLabel(SETTING_NETWORK_WIFI_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpText("lg2", "Login", mydata.ssid2, "100%");););
    M_BOX(GP_LEFT, gpLabel(SETTING_NETWORK_WIFI_PASSWORD[mydata.lng]); M_BOX(GP_RIGHT, gpText("ps2", "Password", mydata.wifi_pass2, "100%", sizeof(mydata.wifi_pass2) - 1);));
    GP.HR();
    M_BOX(GP_LEFT, gpLabel(SETTING_WIFI_PRIO[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("wifi_prio", SETTING_WIFI_PRIO_LIST[mydata.lng], mydata.wifi_prio);););
    GP.SEND(SETTING_WIFI_BACKUP_NOTE[mydata.lng]);
    GP.BREAK();
    M_BOX(GP_CENTER, gpButtonMini("wifi_btn", SETTING_WIFI_CONNECT_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
  GP.BREAK();
  M_BOX(GP_CENTER, gpButtonMini("wifi_forget", SETTING_WIFI_FORGET_BTN[mydata.lng], "", GP_RED, "", 0, 1););
GP.BLOCK_END();
  GP.FORM_END();

#if !defined(NO_CLOUD) && !defined(CLOUD_HIDE_UI)
  // сервис управления (cloud.h): часы сами подключаются к серверу владельца (CLOUD_HIDE_UI в hw_config.h — скрыть)
  GP.FORM_BEGIN("/setting");
  GP.BLOCK_THIN_BEGIN();
  M_BOX(GP_CENTER, gpLabel(CLOUD_NAME[mydata.lng]););
  GP.HR();
  M_BOX(GP_LEFT, gpLabel(CLOUD_ENABLE_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("cloud_en", mydata.cloud_enable, GP_BLUE);););
  M_BOX(GP_LEFT, gpLabel(CLOUD_HOST_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpText("cloud_host", "clocks.example.com", mydata.cloud_host, "100%", sizeof(mydata.cloud_host) - 1);););
  M_BOX(GP_LEFT, gpLabel(CLOUD_KEY_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpText("cloud_key", "", mydata.cloud_key, "100%", sizeof(mydata.cloud_key) - 1);););
  M_BOX(GP_LEFT, gpLabel(CLOUD_ID_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpLabel(cloudId);););
  M_BOX(GP_LEFT, gpLabel(CLOUD_STATUS_NAME[mydata.lng]); M_BOX(GP_RIGHT, GP.LABEL(cloudStatusText(), "cldst");););
  GP.BLOCK_END();
  GP.FORM_END();
#endif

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
#ifdef NIXIE_PWM
// анимация яркости ламп (эффект цифр «Анимация яркости») — применяется сразу, без перезагрузки
GP.HR();
M_BOX(GP_CENTER, gpLabel(WAVE_LABEL[mydata.lng]););
M_BOX(GP_LEFT, gpLabel(WAVE_MODE_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("anim_mode", WAVE_MODE_ARRAY[mydata.lng], mydata.anim_mode, 0, 0, 0);););
M_BOX(GP_LEFT, gpLabel(WAVE_MIN_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("wave_min", mydata.wave_min, 0, BANIM_BASE_MAX, 5, 0, GP_BLUE, "60px", 0);););
M_BOX(GP_LEFT, gpLabel(WAVE_PEAK_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("anim_peak", mydata.anim_peak, 10, 100, 5, 0, GP_BLUE, "60px", 0);););
M_BOX(GP_LEFT, gpLabel(WAVE_ATTACK_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("wave_attack", mydata.wave_attack, BANIM_ATTACK_MIN, BANIM_ATTACK_MAX, 5, 0, GP_BLUE, "60px", 0);););
M_BOX(GP_LEFT, gpLabel(WAVE_DECAY_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("wave_decay", mydata.wave_decay, BANIM_DECAY_MIN, BANIM_DECAY_MAX, 50, 0, GP_BLUE, "60px", 0);););
M_BOX(GP_LEFT, gpLabel(WAVE_POWER_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("anim_power", mydata.anim_power / 10.0f, BANIM_POWER_MIN_X10 / 10.0f, BANIM_POWER_MAX_X10 / 10.0f, 0.1f, 1, GP_BLUE, "60px", 0);););
M_BOX(GP_LEFT, gpLabel(WAVE_STEP_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("wave_step", mydata.wave_step, BANIM_STEP_MIN, BANIM_STEP_MAX, 10, 0, GP_BLUE, "60px", 0);););
M_BOX(GP_LEFT, gpLabel(WAVE_SENSOR_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("anim_sensor", mydata.anim_sensor);););
M_BOX(GP_LEFT, gpLabel(WAVE_SYNC_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("anim_sync", mydata.anim_sync);););
M_BOX(GP_CENTER, gpButtonMini("wave_def", WAVE_DEFAULTS_BTN[mydata.lng], "", GP_BLUE, "", 0, 1););
GP.HR();
#endif

GP.BREAK();
M_BOX(GP_LEFT, gpLabel(DISPLAY_MODE_ANIM_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("animdots", DISPLAY_MODE_ANIM_ARRAY[mydata.lng], mydata.animdots, 0, 0, 1);););
#if defined(IV_13) || defined(IV_20) || defined(IN_14)
GP.BREAK();
M_BOX(GP_LEFT, gpLabel(DISPLAY_DOTS_ANIM_NAME[mydata.lng]); M_BOX(GP_RIGHT, gpSelect("iv13_dots_anim", DISPLAY_DOTS_ANIM_ARRAY[mydata.lng], mydata.iv13_dots_anim, 0, 0, 1);););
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

#ifdef CATHODE_CLEAN
    GP.BLOCK_THIN_BEGIN();
    M_BOX(GP_CENTER, gpLabel(CLEAN_LABEL[mydata.lng]););
    GP.HR();
    M_BOX(GP_CENTER, GP.LABEL(CLEAN_NOTE[mydata.lng], "", GP_DEFAULT, 13, 0, 1););
    M_BOX(GP_LEFT, gpLabel(REBOOT_ENABLE[mydata.lng]); M_BOX(GP_RIGHT, gpSwitch("clean_enable", mydata.clean_enable, GP_BLUE);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(CLEAN_TIME[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("clean_hour", mydata.clean_hour, 0, 23, 1, 0, GP_BLUE, "50px", 0); gpLabel(":"); gpSpinner("clean_min", mydata.clean_minute, 0, 59, 1, 0, GP_BLUE, "50px", 0);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(CLEAN_MINUTES[mydata.lng]); M_BOX(GP_RIGHT, gpSpinner("clean_minutes", mydata.clean_minutes, 1, 60, 1, 0, GP_BLUE, "50px", 0);););
    GP.BREAK();
    M_BOX(GP_LEFT, gpLabel(ALARM_TEST[mydata.lng]);
      M_BOX(GP_RIGHT, {
        bool on = clean_active || clean_cmd == 1;
        gpButtonMini("clean_test", on ? ALARM_TEST_STOP[mydata.lng] : ALARM_TEST_START[mydata.lng], "", on ? GP_RED : GP_GREEN, "80px");
      });
    );
    GP.SEND(F("<input type='hidden' name='_eval' id='cctst'>\n"));
    GP.BLOCK_END();
#endif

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
  if (sortLedLevels()) settingsWriteNow();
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
  if (sortBrightLevels()) settingsWriteNow();  // порядок уровней по порогу перед выводом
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
