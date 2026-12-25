// Обработка запросов веб-интерфейса: кнопки, поля, вход (action)
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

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
      settingsWriteNow();
      ArduinoOTA.setPassword(webPass);   // он же — пароль прошивки по сети
      log_add('I', "Web password changed");
    } else {
      log_add('W', "Web password change rejected (newlen=%d)", newPass.length());
    }
    return;
  }
  
  if (ui.click()) {
    if (ui.click("rst")) {
      settingsWriteNow();   // настройки пишутся с задержкой — сохранить перед перезагрузкой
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
    // проверка поведения без сети (кнопок на странице нет; wifi_conn.h): POST /GP_click?dbg_wifi_drop=<с> —
    // оборвать связь, dbg_wifi_boot=<с> — перезагрузка без сети, dbg_wifi_cold=<с> — то же, как после отключения питания
    int dbgS = 0;
    if (ui.clickInt("dbg_wifi_drop", dbgS) && dbgS > 0) wifiTestDrop(dbgS);
    if (ui.clickInt("dbg_wifi_boot", dbgS) && dbgS > 0) wifiTestBoot(dbgS, false);
    if (ui.clickInt("dbg_wifi_cold", dbgS) && dbgS > 0) wifiTestBoot(dbgS, true);
    if (ui.click("wifi_btn")) {
      // сохранить и перезагрузиться: при загрузке часы подключатся к сети, а если не выйдет —
      // снова поднимут точку доступа (раньше при неверном пароле часы оставались без сети и без точки)
      mydata.ap_mode = false;
      settingsWriteNow();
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
    if (ui.clickStr("lg2", mydata.ssid2, sizeof(mydata.ssid2)));
    if (ui.clickStr("ps2", mydata.wifi_pass2, sizeof(mydata.wifi_pass2)));
    if (ui.click("wifi_prio")) mydata.wifi_prio = constrain(ui.getInt("wifi_prio"), 0, 1);
    if (ui.clickStr("ap", mydata.owMapApiKey, sizeof(mydata.owMapApiKey))) owm_request = true;
    if (ui.clickStr("ct", mydata.owCity, sizeof(mydata.owCity))) owm_request = true;
    if (ui.clickStr("api_narod", mydata.NarodmoonApi, sizeof(mydata.NarodmoonApi))) narod_request = true;
    if (ui.clickStr("id_narod", mydata.NarodmoonID, sizeof(mydata.NarodmoonID))) narod_request = true;
#ifndef CLOUD_HIDE_UI   // блок скрыт — менять настройки сервиса из веб-интерфейса нельзя
    // сервис управления (cloud.h): адрес — только буквы, цифры, точка и дефис; ключ — буквы, цифры, _ и -
    // (оба уходят в URL и JSON без экранирования)
    if (ui.click("cloud_en")) { mydata.cloud_enable = ui.getBool("cloud_en"); cloudRestart = true; }
    if (ui.clickStr("cloud_host", mydata.cloud_host, sizeof(mydata.cloud_host))) {
      cloudFilter(mydata.cloud_host, ".-");
      cloudRestart = true;
    }
    if (ui.clickStr("cloud_key", mydata.cloud_key, sizeof(mydata.cloud_key))) {
      cloudFilter(mydata.cloud_key, "_-");
      cloudRestart = true;
    }
#endif
    if (ui.click("WiFi_List_Select")) {
      ui.copyInt("WiFi_List_Select", scan_list_idx);
      if (scan_list_idx < scan_count) strlcpy(mydata.ssid, scan_ssids[scan_list_idx].c_str(), sizeof(mydata.ssid));
    }
    if (ui.click("WiFi_List_Select2")) {
      ui.copyInt("WiFi_List_Select2", scan_list_idx2);
      if (scan_list_idx2 < scan_count) strlcpy(mydata.ssid2, scan_ssids[scan_list_idx2].c_str(), sizeof(mydata.ssid2));
    }
  if (ui.click("timeZone")) {
    mydata.tz_idx = constrain(ui.getInt("timeZone"), 0, TZ_COUNT - 1);
    ntp_request = true;   // networkTask применит пояс (время на лампах сменится в ту же секунду) и синхронизирует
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
  clickClamp("anim_change", mydata.anim_change, 0, DIGIT_EFFECTS);
#ifdef NIXIE_PWM
  clickClamp("anim_mode", mydata.anim_mode, 0, BANIM_MODES - 1);
  clickClamp("wave_min", mydata.wave_min, 0, BANIM_BASE_MAX);
  if (clickClamp("anim_peak", mydata.anim_peak, 10, 100) && mydata.anim_peak < mydata.wave_min) mydata.anim_peak = mydata.wave_min;
  clickClamp("wave_attack", mydata.wave_attack, BANIM_ATTACK_MIN, BANIM_ATTACK_MAX);
  clickClamp("wave_decay", mydata.wave_decay, BANIM_DECAY_MIN, BANIM_DECAY_MAX);
  clickClamp("wave_step", mydata.wave_step, BANIM_STEP_MIN, BANIM_STEP_MAX);
  if (ui.click("anim_power")) mydata.anim_power = (byte)constrain((long)(ui.getFloat("anim_power") * 10.0f + 0.5f), BANIM_POWER_MIN_X10, BANIM_POWER_MAX_X10);
  if (ui.click("anim_sync")) mydata.anim_sync = ui.getBool("anim_sync");
  if (ui.click("anim_sensor")) mydata.anim_sensor = ui.getBool("anim_sensor");
  if (ui.click("wave_def")) waveDefaults();
#endif
  if (ui.clickInt("anim_by_mode", mydata.anim_by_mode));
  clickClamp("anim_time_mode", mydata.anim_time_mode, 0, 19);
  clickClamp("anim_data_mode", mydata.anim_data_mode, 0, 19);
  clickClamp("anim_change_sec", mydata.anim_change_sec, 1, 255);
  clickClamp("animdots", mydata.animdots, 0, 12);
#if defined(IV_13) || defined(IV_20) || defined(IN_14)
  clickClamp("iv13_dots_anim", mydata.iv13_dots_anim, 0, DOTS_ANIM_COUNT - 1);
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
#ifdef CATHODE_CLEAN
  if (ui.clickInt("clean_enable", mydata.clean_enable));
  clickClamp("clean_hour", mydata.clean_hour, 0, 23);
  clickClamp("clean_min", mydata.clean_minute, 0, 59);
  clickClamp("clean_minutes", mydata.clean_minutes, 1, 60);
  if (ui.click("clean_test")) clean_cmd = (clean_active || clean_cmd == 1) ? 2 : 1;
#endif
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
    settingsChanged();   // запись во флеш через несколько секунд (settingsTick в loop1), а не на каждый шаг ползунка
  }
  if (ui.update()) {
    if (ui.update("lg")) ui.answer(mydata.ssid);
    if (ui.update("cldst")) ui.answer(cloudStatusText());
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
#ifdef CATHODE_CLEAN
    if (ui.update("cctst")) ui.answer(testButtonJs("clean_test", clean_active || clean_cmd == 1));
#endif
  }
}
