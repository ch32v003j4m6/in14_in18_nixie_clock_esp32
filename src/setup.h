// setup(): запуск часов
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

void setup()
{
  setCpuFrequencyMhz(240);
  srcMutex = xSemaphoreCreateMutex();
  init_timers();
  Serial.begin(115200);
  OwmUpdateTimer.stop();
  CoinUpdateTimer.stop();
  
memset(log_entries, 0, sizeof(log_entries));
  log_write_idx = 0;
  log_count = 0;
  log_add('I', "System boot");

  LittleFS.begin(FORMAT_LITTLEFS_IF_FAILED);
  log_add('I', "LittleFS mounted");

  loadLegacyIV13();
  fd.addWithoutWipe(true);
  FDstat_t stat = fd.read();
  // после переразметки флеша (repart.h) настройки ждут в NVS: они не «новые», умолчания не применять
  if (repartRestoreSettings()) stat = FD_READ;
  applyLegacyIV13();
  bool settingsChanged = migrateSettings();
  if (sanitizeSettings()) settingsChanged = true;
  bool freshSettings = (stat != FD_READ && stat != FD_ADD);

  // пароль из /webpass.txt (старые версии) — после чтения настроек, иначе fd.read() его затрёт
  if (LittleFS.exists("/webpass.txt")) {
    File f = LittleFS.open("/webpass.txt", "r");
    if (f) {
      String pass = f.readStringUntil('\n');
      f.close();
      pass.trim();
      if (pass.length() > 0 && pass.length() < sizeof(mydata.webPass)) {
        strlcpy(mydata.webPass, pass.c_str(), sizeof(mydata.webPass));
        settingsChanged = true;
        log_add('I', "Web password migrated from /webpass.txt");
      }
      LittleFS.remove("/webpass.txt");
    }
  }
  if (stat != FD_READ && stat != FD_ADD) {
    log_add('W', "Settings read: %d, using defaults", stat);
    Serial.println("Using default settings");
  } else {
    log_add('I', "Settings read OK");
    Serial.println("Settings read OK");
  }
  if (mydata.webPass[0] == '\0') strcpy(mydata.webPass, "admin");
  strcpy(webPass, mydata.webPass);
  ui.disableAuth();   // вход — своя форма и cookie сессии (web_server.h), не HTTP Basic
  log_add('I', "Web auth enabled");

  if (mydata.NTPserver[0] == '\0') strcpy(mydata.NTPserver, "pool.ntp.org");
  // значения по умолчанию только для новых настроек: GMT+0 и конец отключения 00:00 — допустимый выбор
  if (freshSettings) {
    mydata.GMT = 7;
    mydata.tz_idx = tzIndexForGmt(7);
    if (mydata.offtime_end_h == 0 && mydata.offtime_end_m == 0) mydata.offtime_end_h = 8;
  }
  if (mydata.autoshow_slots == 0) {
    mydata.autoshow_slots = 3;
    mydata.autoshow_min = 10;
    for (byte i = 0; i < 7; i++) mydata.autoshow_select_sec[i] = 10;
    mydata.autoshow_select_sec[0] = 0;
    mydata.autoshow_switch = true;
    mydata.autoshow_select[1] = 1;
    mydata.autoshow_select[2] = 2;
    mydata.autoshow_select[3] = 3;
  }
  if (mydata.buzzer_interval != 5 && mydata.buzzer_interval != 10 && mydata.buzzer_interval != 30 && mydata.buzzer_interval != 60) mydata.buzzer_interval = 5;
  if (mydata.buzzer_duration == 0 || mydata.buzzer_duration > 2000) mydata.buzzer_duration = 150;
  if (mydata.buzzer_volume == 0) mydata.buzzer_volume = 100;
  if (mydata.buzzer_volume > 100) mydata.buzzer_volume = 100;
  if (mydata.buzzer_melody_idx >= BUZZER_MELODY_COUNT) mydata.buzzer_melody_idx = 0;
  if (!mydata.reboot_enable && mydata.reboot_hour == 0 && mydata.reboot_minute == 0) {
    mydata.reboot_hour = 3;
  }
  if (mydata.animdots > 12) mydata.animdots = 0;
#if defined(IV_13) || defined(IV_20)
  if (mydata.iv13_dots_anim >= DOTS_ANIM_COUNT) mydata.iv13_dots_anim = 1;
#else
  if (mydata.iv13_dots_anim >= DOTS_ANIM_COUNT) mydata.iv13_dots_anim = 0;
#endif
  if (mydata.autoshow_slots > 5) mydata.autoshow_slots = 5;
  if (mydata.autoshow_select[0] != 0) {
    byte slots = mydata.autoshow_slots;
    if (slots > 5) slots = 5;
    log_add('W', "Migrate autoshow select 0-based slots=%d s0=%d s1=%d s2=%d", slots,
            mydata.autoshow_select[0], mydata.autoshow_select[1], mydata.autoshow_select[2]);
    for (int idx = slots; idx >= 1; idx--) mydata.autoshow_select[idx] = mydata.autoshow_select[idx - 1];
    mydata.autoshow_select[0] = 0;
    fd.updateNow();
  }
  byte max_select = 7 + mydata.nrd_sens_count;
  if (mydata.autoshow_slots > 0 && mydata.autoshow_select[1] > max_select) {
    log_add('W', "Slot1 invalid (%d), reset to temp", mydata.autoshow_select[1]);
    mydata.autoshow_select[1] = 1;
  }
  if (mydata.autoshow_slots > 1 && mydata.autoshow_select[2] > max_select) {
    log_add('W', "Slot2 invalid (%d), reset to pressure", mydata.autoshow_select[2]);
    mydata.autoshow_select[2] = 2;
  }
  if (mydata.autoshow_slots > 2 && mydata.autoshow_select[3] > max_select) {
    log_add('W', "Slot3 invalid (%d), reset to humidity", mydata.autoshow_select[3]);
    mydata.autoshow_select[3] = 3;
  }

  log_add('I', "SSID: %s", mydata.ssid);
  if (settingsChanged) fd.updateNow();

  timeKeepAfterRestart();   // после программной перезагрузки время известно сразу (ntp_time.h)
  // сохранить время и при любой программной перезагрузке (esp_restart): во время прошивки по сети
  // loop1 стоит, и последняя запись из него устарела бы на время прошивки
  esp_register_shutdown_handler(timeKeepSave);
  WiFiConnect_APcreate();
  OtaUpdate();
  disablePing();

  ui.attachBuild(build);
  ui.attach(action);
  // файлы и прошивка — только после входа: автоматические скачивание/загрузка/удаление GyverPortal
  // работают до action() и пароль не проверяют. Скачивание и загрузку обрабатывает action(),
  // прошивку — свой обработчик /GP_OTAupload (web_server.h)
  ui.uploadAuto(false);
  ui.downloadAuto(false);
  ui.deleteAuto(false);
  ui.renameAuto(false);
  setupWebSecurity();
  ui.start();

  pinMode(HSPI_SS, OUTPUT);
#if defined(IV_13) || defined(IV_20)
  pinMode(G, OUTPUT);
#else
  pinMode(BL, OUTPUT);
  digitalWrite(BL, 1);
#endif

  hspi = new SPIClass(HSPI);
  hspi->begin(HSPI_SCLK, HSPI_MISO, HSPI_MOSI, HSPI_SS);
#ifdef NIXIE_PWM
  npwmInit();   // программный ШИМ ламп для «Волны» (таймер 0 и задача npwm)
#endif

  if (mydata.ws2812_brightness == 0) mydata.ws2812_brightness = 100;
  if (mydata.ws2812_random_sec == 0) mydata.ws2812_random_sec = 10;
  if (mydata.ws2812_br_ranges == 0) {
    mydata.ws2812_lux_min[0] = 0; mydata.ws2812_lux_max[0] = 12; mydata.ws2812_bright_val[0] = 10;
    mydata.ws2812_lux_min[1] = 15; mydata.ws2812_lux_max[1] = 47; mydata.ws2812_bright_val[1] = 30;
    mydata.ws2812_lux_min[2] = 50; mydata.ws2812_lux_max[2] = 97; mydata.ws2812_bright_val[2] = 60;
    mydata.ws2812_lux_min[3] = 100; mydata.ws2812_lux_max[3] = 297; mydata.ws2812_bright_val[3] = 100;
    mydata.ws2812_lux_min_extra[0] = 300; mydata.ws2812_lux_max_extra[0] = 697; mydata.ws2812_bright_val_extra[0] = 150;
    mydata.ws2812_lux_min_extra[1] = 700; mydata.ws2812_lux_max_extra[1] = 15000; mydata.ws2812_bright_val_extra[1] = 200;
    mydata.ws2812_br_ranges = 6;
  }
  if (mydata.ws2812_br_ranges < 6) {
    mydata.ws2812_lux_min_extra[0] = 700; mydata.ws2812_lux_max_extra[0] = 999; mydata.ws2812_bright_val_extra[0] = 170;
    mydata.ws2812_lux_min_extra[1] = 1000; mydata.ws2812_lux_max_extra[1] = 15000; mydata.ws2812_bright_val_extra[1] = 200;
    mydata.ws2812_br_ranges = 6;
  }
  if (mydata.ws2812_br_ranges > 6) mydata.ws2812_br_ranges = 6;
  // яркость индикаторов — уровни mydata.bright_* (см. migrateSettings), прежние nixie_* больше не используются

  ws2812_set_brightness(mydata.ws2812_enable ? lum16(mydata.led_manual) : 0);

  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
  ledcAttachPin(LED_OUTPUT_PIN, PWM_CHANNEL);
  ledcWrite(PWM_CHANNEL, nixiePwmValue(MAX_DUTY_CYCLE));

  ledcSetup(BUZZER_CHANNEL, BUZZER_FREQ, BUZZER_RES_BITS);
  ledcAttachPin(BUZZER_PIN, BUZZER_CHANNEL);
  ledcWrite(BUZZER_CHANNEL, 0);

  hour = 23;
  minute = 22;
  second = 00;
  if (mydata.anim_change_sec == 0) mydata.anim_change_sec = 30;
  if (mydata.anim_change > DIGIT_EFFECTS) mydata.anim_change = 0;

  // синхронизацию времени (SNTP) запускает networkTask, как только есть WiFi (ntpService в tasks.h)
  SwitchDisplayTimer.stop();

  // погода, курсы и narodmon — первым проходом networkTask, загрузка их не ждёт
  rebuildSensorsAutoShowSelect();
  log_add('I', "Sensor select list initialized: len=%d", SensorsAutoShowSelect2.length());
  OwmUpdateTimer.start();
  log_add('I', "Init complete, HW: %d/%d, disp=%d", hour, minute, display);

  CoinUpdateTimer.start();

  SwitchDisplayTimer.stop();
  vemlInit(true);

  //pinMode(BUZZER_PIN, OUTPUT);
  //digitalWrite(BUZZER_PIN, LOW);

  xTaskCreatePinnedToCore (
    ws2812Task,
    "ws2812",
    4096,
    NULL,
    2,
    &ws2812TaskHandle,
    0
  );
  xTaskCreatePinnedToCore (
    vemlTask,
    "veml",
    4096,
    NULL,
    0,
    &vemlTaskHandle,
    1
  );
  xTaskCreatePinnedToCore (
    networkTask,
    "network",
    12288,   // TLS + разбор JSON
    NULL,
    0,
    NULL,
    0
  );
  xTaskCreatePinnedToCore (
    loop2,
    "loop2",
    8192,
    NULL,
    1,
    NULL,
    0
  );
   xTaskCreatePinnedToCore (
    loop1,
    "loop1",
    12288,//12288
    NULL,
    1,
    NULL,
    1
  );
  vTaskDelete(NULL); // удалить loopTask
}

static struct raw_pcb *ping_pcb = NULL;

static u8_t ping_filter(void *arg, struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *addr) {
  pbuf_free(p);
  return 1;
}

void disablePing() {
  ping_pcb = raw_new(IP_PROTO_ICMP);
  if (ping_pcb) {
    raw_recv(ping_pcb, ping_filter, NULL);
    raw_bind(ping_pcb, IP_ADDR_ANY);
    log_add('I', "Ping blocked");
  }
}
