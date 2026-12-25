// Настройки: импорт NixieClock_IV13, миграции версий, проверка значений
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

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
  if (o.dots_switch) mydata.iv13_dots_anim = DOTS_ANIM_RANDOM;   // «случайные точки» — теперь вариант анимации
  mydata.bright_auto = o.bright_auto;
  mydata.bright_manual = lumOldToNew(o.bright_manual);   // там шкала была линейной
  mydata.bright_levels = o.bright_levels;
  mydata.bright_hyst = o.bright_hyst;
  memcpy(mydata.bright_lux, o.bright_lux, sizeof(mydata.bright_lux));
  for (byte i = 0; i < BRIGHT_MAX_LEVELS; i++) mydata.bright_pct[i] = lumOldToNew(o.bright_pct[i]);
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
void migrateV5();
void migrateV6();
void migrateV7();
void migrateV8();
void migrateV9();
void migrateV10();
void waveDefaults();
void migrateV12(byte from);
void migrateV13();

// Миграция старых настроек этой прошивки (новые поля в конце структуры пришли нулями)
bool migrateSettings()
{
  if (mydata.cfg_ver >= CFG_VER) return false;
  byte from = mydata.cfg_ver;
  if (mydata.cfg_ver < 1) migrateV1();
  if (mydata.cfg_ver < 2) migrateV2();
  if (mydata.cfg_ver < 3) migrateV3();
  if (mydata.cfg_ver < 4) migrateV4();
  if (from >= 2 && from < 5) migrateV5();   // v2 и уровни по умолчанию уже дают новую шкалу
  if (from >= 1 && from < 6) migrateV6();   // то же для v1
  if (from < 7) migrateV7();
  if (from < 8) migrateV8();
  if (from < 9) migrateV9();
  if (from < 10) migrateV10();
  if (from < 12) migrateV12(from);   // v11–12: анимация яркости ламп (сразу в нумерации v13)
  else if (from < 13) migrateV13();  // v13: убран режим «Статично»
  if (from >= 12 && from < 14) mydata.anim_sensor = 1;   // v14: яркость анимации по датчику (v<12 — в waveDefaults)
  if (from < 15) mydata.cloud_enable = 1;   // v15: сервис управления включён по умолчанию (новые часы — тоже)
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

// v4: громкость в децибелах (buzzerDuty в clock_logic.h). Прежняя шкала: скважность = % / 2, уровень
// 20·lg(sin(π·%/200)) дБ. Пересчёт сохраняет ту же громкость: % = 100 + дБ · 99 / 30
// (таблица VOLUME_OLD_TO_NEW в clock_logic.h)
void migrateV4()
{
  mydata.buzzer_volume = volumeOldToNew(mydata.buzzer_volume);
  for (byte i = 0; i < mydata.alarm_count && i < ALARM_MAX; i++)
    mydata.alarms[i].volume = volumeOldToNew(mydata.alarms[i].volume);
}

// v5: яркость подсветки по ощущению (lum16 в clock_logic.h) вместо доли мощности — пересчёт,
// чтобы подсветка светила как раньше (таблица LUM_OLD_TO_NEW)
void migrateV5()
{
  mydata.led_manual = lumOldToNew(mydata.led_manual);
  for (byte i = 0; i < mydata.led_levels && i < BRIGHT_MAX_LEVELS; i++)
    mydata.led_pct[i] = lumOldToNew(mydata.led_pct[i]);
}

// v6: яркость индикаторов по той же шкале (lum16), ШИМ 12 бит — пересчёт, чтобы светили как раньше
void migrateV6()
{
  mydata.bright_manual = lumOldToNew(mydata.bright_manual);
  for (byte i = 0; i < mydata.bright_levels && i < BRIGHT_MAX_LEVELS; i++)
    mydata.bright_pct[i] = lumOldToNew(mydata.bright_pct[i]);
}

// v7: тренировка катодов — выключена, по умолчанию 03:00 на 10 минут
void migrateV7()
{
  mydata.clean_enable = 0;
  mydata.clean_hour = 3;
  mydata.clean_minute = 0;
  mydata.clean_minutes = 10;
}

// v8: время через системный SNTP; часовой пояс — из списка, прежний GMT±N -> «UTC±N»
void migrateV8()
{
  mydata.tz_idx = tzIndexForGmt(mydata.GMT);
}

// v9: у IN-14 появилась настройка анимации точек — начать с прежней бегущей, без «случайной»
// (поля раньше у IN-14 не использовались и могли быть любыми)
void migrateV9()
{
#ifdef IN_14
  mydata.iv13_dots_anim = 0;
  mydata.dots_switch = 0;
#endif
}

// v10: «случайные точки» — не отдельный переключатель, а последний вариант анимации точек
void migrateV10()
{
  if (mydata.dots_switch) mydata.iv13_dots_anim = DOTS_ANIM_RANDOM;
  mydata.dots_switch = 0;
}

// «Волна»: параметры по умолчанию
void waveDefaults()
{
  mydata.wave_min = BANIM_BASE_BRIGHTNESS;
  mydata.wave_attack = BANIM_ATTACK_TIME_MS;
  mydata.wave_decay = BANIM_DECAY_TIME_MS;
  mydata.wave_step = BANIM_WAVE_STEP_MS;
  mydata.anim_peak = BANIM_PEAK_BRIGHTNESS;
  mydata.anim_power = BANIM_DECAY_POWER_X10;
  mydata.anim_sync = BANIM_SYNC_DIGITS;
  mydata.anim_sensor = 1;
}

// v12: «Волна» стала «Анимацией яркости» с режимами; направление прежней волны переносится в режим,
// параметры — новые по умолчанию (умолчание режима — «туда-обратно», как прежняя волна)
// v13: режим «Статично» (0) убран, остальные сдвинулись на 1; «Статично» -> «туда-обратно»
void migrateV13()
{
  mydata.anim_mode = mydata.anim_mode == 0 ? BANIM_WAVE_PING_PONG : (byte)(mydata.anim_mode - 1);
}

void migrateV12(byte from)
{
  byte mode = BANIM_WAVE_PING_PONG;
  if (from >= 11) mode = mydata.wave_dir == 1 ? BANIM_WAVE_LTR : mydata.wave_dir == 2 ? BANIM_WAVE_RTL : BANIM_WAVE_PING_PONG;
  waveDefaults();
  mydata.anim_mode = mode;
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
      mydata.led_pct[i] = lumOldToNew((val[i] * 100 + 127) / 255);
    }
    mydata.led_manual = lumOldToNew(mydata.ws2812_brightness ? (mydata.ws2812_brightness * 100 + 127) / 255 : 40);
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
    mydata.bright_pct[n] = lumOldToNew((mydata.nixie_bright_val[i] * 100 + 127) / 255);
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
  TERM(mydata.cloud_host); TERM(mydata.cloud_key); TERM(mydata.cloud_secret);
  TERM(mydata.ssid2); TERM(mydata.wifi_pass2);
  if (mydata.wifi_prio > 1) { mydata.wifi_prio = 0; changed = true; }
  if (mydata.cloud_enable > 1) { mydata.cloud_enable = 1; changed = true; }
  for (const char* p = mydata.cloud_host; *p; p++)
    if (!isalnum((unsigned char)*p) && *p != '.' && *p != '-') { mydata.cloud_host[0] = 0; changed = true; break; }
  for (const char* p = mydata.cloud_key; *p; p++)
    if (!isalnum((unsigned char)*p) && *p != '_' && *p != '-') { mydata.cloud_key[0] = 0; changed = true; break; }
#ifndef NO_CLOUD
#ifdef CLOUD_DEFAULT_HOST   // свои часы (cloud_secrets.h): пустые адрес и ключ — значения по умолчанию
  if (!mydata.cloud_host[0] && CLOUD_DEFAULT_HOST[0]) { strlcpy(mydata.cloud_host, CLOUD_DEFAULT_HOST, sizeof(mydata.cloud_host)); changed = true; }
  if (!mydata.cloud_key[0] && CLOUD_DEFAULT_KEY[0]) { strlcpy(mydata.cloud_key, CLOUD_DEFAULT_KEY, sizeof(mydata.cloud_key)); changed = true; }
#endif
#ifdef CLOUD_HIDE_UI        // блок в веб-интерфейсе скрыт — выключить сервис нельзя, он всегда включён
  if (!mydata.cloud_enable) { mydata.cloud_enable = 1; changed = true; }
#endif
#endif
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
  if (mydata.clean_enable > 1) { mydata.clean_enable = 1; changed = true; }
  if (mydata.clean_hour > 23) { mydata.clean_hour = 3; changed = true; }
  if (mydata.clean_minute > 59) { mydata.clean_minute = 0; changed = true; }
  if (mydata.clean_minutes < 1 || mydata.clean_minutes > 60) { mydata.clean_minutes = 10; changed = true; }
  if (mydata.tz_idx >= TZ_COUNT) { mydata.tz_idx = tzIndexForGmt(mydata.GMT); changed = true; }
  if (mydata.wave_min > BANIM_BASE_MAX || mydata.anim_peak > 100 || mydata.anim_peak < mydata.wave_min ||
      mydata.wave_attack < BANIM_ATTACK_MIN || mydata.wave_attack > BANIM_ATTACK_MAX ||
      mydata.wave_decay < BANIM_DECAY_MIN || mydata.wave_decay > BANIM_DECAY_MAX ||
      mydata.wave_step < BANIM_STEP_MIN || mydata.wave_step > BANIM_STEP_MAX ||
      mydata.anim_power < BANIM_POWER_MIN_X10 || mydata.anim_power > BANIM_POWER_MAX_X10 || mydata.anim_sync > 1 || mydata.anim_sensor > 1) {
    waveDefaults();
    changed = true;
  }
  if (mydata.anim_mode >= BANIM_MODES) { mydata.anim_mode = BANIM_WAVE_PING_PONG; changed = true; }
  return changed;
}
