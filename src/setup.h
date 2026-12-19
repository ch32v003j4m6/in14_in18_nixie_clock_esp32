void disablePing();

// ---------- Настройки: импорт, миграция, проверка ----------

// Файл настроек прошивки NixieClock_IV13 (часы IV-13 до перехода на эту прошивку): 'B' + 504 байта.
// Раскладка полей другая, поэтому переносим только то, что совпадает по смыслу.
struct LegacyIV13Data {
  char ssid[40];
  char pass[64];
  char owMapApiKey[60];
  char owCity[40];
  char NTPserver[40];
  char NarodmoonApi[20];
  char NarodmoonApiMD5[40];
  char NarodmoonID[10];
  char NameSensor[5][20];
  byte display, mode, animdots, modetime, lng, displaypressure, displayhumidity, displaytemperature;
  int GMT;
  boolean dots_switch, seconds_switch, autoshow_switch, random_autoshow_switch, sw1, sw2, sw3, sw4, sw5;
  bool dispset[7];
  byte nrd_sens0, nrd_sens1, nrd_sens2;
  byte nrd_sens[5];
  byte nrd_type_sensor[6];
  byte autoshow_min, autoshow_slots, autoshow_select[6], autoshow_select_sec[7], autoshow_animations_select;
  byte anim_change;
  byte bright_auto, bright_manual, bright_levels, bright_hyst;
  uint16_t bright_lux[BRIGHT_MAX_LEVELS];
  byte bright_pct[BRIGHT_MAX_LEVELS];
};
static_assert(sizeof(LegacyIV13Data) == 504, "LegacyIV13Data layout must match NixieClock_IV13 v3");

LegacyIV13Data* legacyIV13 = NULL;

// До fd.read(): если на флеше файл настроек IV-13 — прочитать его и удалить (иначе FileData
// принял бы его за свою старую версию и разложил байты по чужим полям)
void loadLegacyIV13()
{
  if (sizeof(Data) + 1 == sizeof(LegacyIV13Data) + 1) return;   // размеры совпали бы — не различить
  File f = LittleFS.open("/setting.dat", "r");
  if (!f) return;
  bool legacy = f.size() == sizeof(LegacyIV13Data) + 1 && f.read() == 'B';
  if (legacy) {
    legacyIV13 = new LegacyIV13Data;
    legacy = f.read((uint8_t*)legacyIV13, sizeof(LegacyIV13Data)) == sizeof(LegacyIV13Data);
  }
  f.close();
  // дополнительная проверка, что это действительно файл IV-13: поля в допустимых пределах
  if (legacy) legacy = legacyIV13->GMT >= -12 && legacyIV13->GMT <= 14 && legacyIV13->lng <= 1 &&
                       legacyIV13->bright_levels >= 2 && legacyIV13->bright_levels <= BRIGHT_MAX_LEVELS;
  if (!legacy) {
    delete legacyIV13;
    legacyIV13 = NULL;
    return;
  }
  LittleFS.remove("/setting.dat");
  log_add('W', "Found NixieClock_IV13 settings, importing");
}

// После fd.read(): перенести поля из файла IV-13
void applyLegacyIV13()
{
  if (!legacyIV13) return;
  LegacyIV13Data& o = *legacyIV13;
#define CPY_STR(dst, src) do { memcpy(dst, src, min(sizeof(dst), sizeof(src))); dst[sizeof(dst) - 1] = 0; } while (0)
  CPY_STR(mydata.ssid, o.ssid);
  CPY_STR(mydata.wifi_pass, o.pass);
  CPY_STR(mydata.owMapApiKey, o.owMapApiKey);
  CPY_STR(mydata.owCity, o.owCity);
  CPY_STR(mydata.NTPserver, o.NTPserver);
  CPY_STR(mydata.NarodmoonApi, o.NarodmoonApi);
  CPY_STR(mydata.NarodmoonID, o.NarodmoonID);
#undef CPY_STR
  mydata.lng = o.lng;
  mydata.GMT = o.GMT;
  mydata.seconds_switch = o.seconds_switch;
  mydata.dots_switch = o.dots_switch;
  mydata.bright_auto = o.bright_auto;
  mydata.bright_manual = o.bright_manual;
  mydata.bright_levels = o.bright_levels;
  mydata.bright_hyst = o.bright_hyst;
  memcpy(mydata.bright_lux, o.bright_lux, sizeof(mydata.bright_lux));
  memcpy(mydata.bright_pct, o.bright_pct, sizeof(mydata.bright_pct));
  mydata.veml_enable = true;
  mydata.cfg_ver = CFG_VER;
  delete legacyIV13;
  legacyIV13 = NULL;
  log_add('I', "NixieClock_IV13 settings imported (WiFi %s)", mydata.ssid);
}

void migrateV1();
void migrateV2();
void migrateV3();
void migrateV4();

// Миграция старых настроек этой прошивки (новые поля в конце структуры пришли нулями)
bool migrateSettings()
{
  if (mydata.cfg_ver >= CFG_VER) return false;
  if (mydata.cfg_ver < 1) migrateV1();
  if (mydata.cfg_ver < 2) migrateV2();
  if (mydata.cfg_ver < 3) migrateV3();
  if (mydata.cfg_ver < 4) migrateV4();
  mydata.cfg_ver = CFG_VER;
  log_add('I', "Settings migrated to v%d (levels=%d, led levels=%d, alarms=%d)", CFG_VER, mydata.bright_levels, mydata.led_levels, mydata.alarm_count);
  return true;
}

// Будильник с настройками по умолчанию: 08:00, все дни, выключен
void alarmDefaults(AlarmCfg& a)
{
  a.enable = 0;
  a.hour = 8;
  a.minute = 0;
  a.melody = 0;
  a.duration = 30;
  a.volume = 100;
  a.days = 0x7F;
}

// v4: громкость в децибелах (buzzerDuty в task.h). Прежняя шкала: скважность = % / 2, уровень
// 20·lg(sin(π·%/200)) дБ. Пересчёт сохраняет ту же громкость: % = 100 + дБ · 99 / 30
static const byte VOLUME_OLD_TO_NEW[101] = {
  0, 1, 1, 12, 21, 27, 32, 37, 40, 44, 47, 50, 52, 54, 56, 58, 60, 62, 63, 65,
  66, 68, 69, 70, 71, 72, 74, 75, 76, 76, 77, 78, 79, 80, 81, 81, 82, 83, 83, 84,
  85, 85, 86, 87, 87, 88, 88, 89, 89, 90, 90, 91, 91, 91, 92, 92, 93, 93, 93, 94,
  94, 94, 95, 95, 95, 95, 96, 96, 96, 96, 97, 97, 97, 97, 98, 98, 98, 98, 98, 98,
  99, 99, 99, 99, 99, 99, 99, 99, 99, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
  100
};

byte volumeOldToNew(byte v)
{
  return VOLUME_OLD_TO_NEW[v > 100 ? 100 : v];
}

void migrateV4()
{
  mydata.buzzer_volume = volumeOldToNew(mydata.buzzer_volume);
  for (byte i = 0; i < mydata.alarm_count && i < ALARM_MAX; i++)
    mydata.alarms[i].volume = volumeOldToNew(mydata.alarms[i].volume);
}

// v3: несколько будильников — прежний единственный становится первым
void migrateV3()
{
  memset(mydata.alarms, 0, sizeof(mydata.alarms));
  AlarmCfg& a = mydata.alarms[0];
  alarmDefaults(a);
  bool unset = !mydata.alarm_enable && mydata.alarm_hour == 0 && mydata.alarm_minute == 0;
  if (!unset) {
    a.enable = mydata.alarm_enable ? 1 : 0;
    a.hour = mydata.alarm_hour;
    a.minute = mydata.alarm_minute;
    a.melody = mydata.alarm_melody_idx;
    if (mydata.alarm_duration) a.duration = mydata.alarm_duration;
    a.volume = mydata.alarm_volume;
  }
  mydata.alarm_count = 1;
}

// v2: яркость подсветки WS2812 — прежние диапазоны (порог «от» и яркость 0..255) -> уровни, ручная 0..255 -> %
void migrateV2()
{
  int lux[num_ranges] = {mydata.ws2812_lux_min[0], mydata.ws2812_lux_min[1], mydata.ws2812_lux_min[2],
                         mydata.ws2812_lux_min[3], mydata.ws2812_lux_min_extra[0], mydata.ws2812_lux_min_extra[1]};
  byte val[num_ranges] = {mydata.ws2812_bright_val[0], mydata.ws2812_bright_val[1], mydata.ws2812_bright_val[2],
                          mydata.ws2812_bright_val[3], mydata.ws2812_bright_val_extra[0], mydata.ws2812_bright_val_extra[1]};
  byte cnt = min<byte>(mydata.ws2812_br_ranges, num_ranges);
  bool any = false;
  for (byte i = 0; i < cnt; i++) if (val[i] || lux[i]) any = true;
  if (cnt >= 2 && any) {
    mydata.led_levels = cnt;
    mydata.led_hyst = 10;
    for (byte i = 0; i < cnt; i++) {
      mydata.led_lux[i] = constrain(lux[i], 0, 65535);
      mydata.led_pct[i] = (val[i] * 100 + 127) / 255;
    }
    mydata.led_manual = mydata.ws2812_brightness ? (mydata.ws2812_brightness * 100 + 127) / 255 : 40;
    sortLedLevels();
  } else {
    setLedDefaults();
  }
}

// v1: пароль WiFi 20 -> 64 символа, яркость индикаторов — уровни
void migrateV1()
{
  // 1) пароль WiFi: pass_v1[20] -> wifi_pass[64] (в pass_v1 может не быть завершающего нуля)
  if (!mydata.wifi_pass[0] && mydata.pass_v1[0]) {
    char p[sizeof(mydata.pass_v1) + 1];
    memcpy(p, mydata.pass_v1, sizeof(mydata.pass_v1));
    p[sizeof(mydata.pass_v1)] = 0;
    strlcpy(mydata.wifi_pass, p, sizeof(mydata.wifi_pass));
  }
  // 2) яркость индикаторов: прежние диапазоны «люкс от-до | ярк.» -> уровни «от, лк — яркость, %»
  byte n = 0;
  for (byte i = 0; i < num_ranges && n < BRIGHT_MAX_LEVELS; i++) {
    if (mydata.nixie_lux_max[i] <= mydata.nixie_lux_min[i]) continue;
    mydata.bright_lux[n] = constrain(mydata.nixie_lux_min[i], 0, 65535);
    mydata.bright_pct[n] = (mydata.nixie_bright_val[i] * 100 + 127) / 255;
    n++;
  }
  if (n >= 2) {
    mydata.bright_auto = 1;
    mydata.bright_manual = 100;
    mydata.bright_levels = n;
    mydata.bright_hyst = 10;
  } else {
    setBrightDefaults();
  }
}

// Проверка значений после чтения: завершающие нули строк, допустимые диапазоны
bool sanitizeSettings()
{
  bool changed = false;
#define TERM(s) do { if (s[sizeof(s) - 1]) { s[sizeof(s) - 1] = 0; changed = true; } } while (0)
  TERM(mydata.ssid); TERM(mydata.wifi_pass); TERM(mydata.owMapApiKey); TERM(mydata.owCity);
  TERM(mydata.NTPserver); TERM(mydata.NarodmoonApi); TERM(mydata.NarodmoonApiMD5);
  TERM(mydata.NarodmoonID); TERM(mydata.webPass);
#undef TERM
  if (mydata.GMT < -12 || mydata.GMT > 12) { mydata.GMT = 7; changed = true; }
  if (mydata.lng > 1) { mydata.lng = 0; changed = true; }
  if (mydata.ntp_sync_interval < 10 || mydata.ntp_sync_interval > 1440) {   // 0 — запрос к NTP-серверу каждую секунду
    mydata.ntp_sync_interval = mydata.ntp_sync_interval ? constrain(mydata.ntp_sync_interval, 10, 1440) : 60;
    changed = true;
  }
  if (mydata.nrd_sens_count > NAROD_MAX) { mydata.nrd_sens_count = NAROD_MAX; changed = true; }
  if (mydata.bright_levels < 2 || mydata.bright_levels > BRIGHT_MAX_LEVELS) { setBrightDefaults(); changed = true; }
  if (mydata.bright_auto > 1) { mydata.bright_auto = 1; changed = true; }
  if (mydata.bright_manual > 100) { mydata.bright_manual = 100; changed = true; }
  if (mydata.bright_hyst > 50) { mydata.bright_hyst = 10; changed = true; }
  for (byte i = 0; i < BRIGHT_MAX_LEVELS; i++)
    if (mydata.bright_pct[i] > 100) { mydata.bright_pct[i] = 100; changed = true; }
  if (sortBrightLevels()) changed = true;
  if (mydata.led_levels < 2 || mydata.led_levels > BRIGHT_MAX_LEVELS) { setLedDefaults(); changed = true; }
  if (mydata.led_manual > 100) { mydata.led_manual = 100; changed = true; }
  if (mydata.led_hyst > 50) { mydata.led_hyst = 10; changed = true; }
  for (byte i = 0; i < BRIGHT_MAX_LEVELS; i++)
    if (mydata.led_pct[i] > 100) { mydata.led_pct[i] = 100; changed = true; }
  if (sortLedLevels()) changed = true;
  if (mydata.alarm_count > ALARM_MAX) { mydata.alarm_count = 1; changed = true; }
  for (byte i = 0; i < mydata.alarm_count; i++) {
    AlarmCfg& a = mydata.alarms[i];
    AlarmCfg old = a;
    a.enable = a.enable ? 1 : 0;
    if (a.hour > 23) a.hour = 8;
    if (a.minute > 59) a.minute = 0;
    if (a.melody >= MELODY_COUNT) a.melody = 0;
    if (a.duration < 5 || a.duration > 120) a.duration = 30;
    if (a.volume > 100) a.volume = 100;
    a.days &= 0x7F;
    if (memcmp(&old, &a, sizeof(a))) changed = true;
  }
  return changed;
}

void setup()
{
  setCpuFrequencyMhz(240);
  ntpMutex = xSemaphoreCreateMutex();
  srcMutex = xSemaphoreCreateMutex();
  init_timers();
  Serial.begin(115200);
  NtpSyncTimer.stop();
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
  ui.disableAuth();   // вход — своя форма и cookie сессии (webui.h), не HTTP Basic
  log_add('I', "Web auth enabled");

  if (mydata.NTPserver[0] == '\0') strcpy(mydata.NTPserver, "pool.ntp.org");
  // значения по умолчанию только для новых настроек: GMT+0 и конец отключения 00:00 — допустимый выбор
  if (freshSettings) {
    mydata.GMT = 7;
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
  if (mydata.iv13_dots_anim > 2) mydata.iv13_dots_anim = 1;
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

  WiFiConnect_APcreate();
  OtaUpdate();
  disablePing();

  ui.attachBuild(build);
  ui.attach(action);
  // файлы и прошивка — только после входа: автоматические скачивание/загрузка/удаление GyverPortal
  // работают до action() и пароль не проверяют. Скачивание и загрузку обрабатывает action(),
  // прошивку — свой обработчик /GP_OTAupload (webui.h)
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

  ws2812_set_brightness(mydata.ws2812_enable ? pctToBright(mydata.led_manual) : 0);

  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
  ledcAttachPin(LED_OUTPUT_PIN, PWM_CHANNEL);
  ledcWrite(PWM_CHANNEL, nixiePwmValue(MAX_DUTY_CYCLE));



  ledcSetup(BUZZER_CHANNEL, BUZZER_FREQ, PWM_RESOLUTION);
  ledcAttachPin(BUZZER_PIN, BUZZER_CHANNEL);
  ledcWrite(BUZZER_CHANNEL, 0);

  hour = 23;
  minute = 22;
  second = 00;
  if (mydata.anim_change_sec == 0) mydata.anim_change_sec = 30;

  if (WiFi.status() == WL_CONNECTED) {
    log_add('I', "NTP init update");
    NTPClientUpdate(true);   // при неудаче networkTask повторит через 3 с
  } else {
    log_add('W', "WiFi not connected, skipping NTP init");
  }
  NtpSyncTimer.setInterval(mydata.ntp_sync_interval * 60000UL);
  NtpSyncTimer.start();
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