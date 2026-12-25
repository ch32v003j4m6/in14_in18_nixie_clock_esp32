// Настройки в LittleFS (/setting.dat): структура Data, будильники, версия миграции; объекты FileData и GyverPortal
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

#define BRIGHT_MAX_LEVELS 8   // максимум уровней яркости индикаторов
#define NAROD_MAX 8           // максимум датчиков narodmon с одного прибора
#define CFG_VER 15            // версия миграции настроек (поле cfg_ver)

#define ALARM_MAX 6
struct AlarmCfg {
  byte enable;     // 0/1
  byte hour, minute;
  byte melody;     // номер мелодии (melodies[])
  byte duration;   // повторять мелодию, с (5..120)
  byte volume;     // громкость, % (0..100)
  byte days;       // дни недели: бит 0 — Пн … бит 6 — Вс
};

struct Data {
  char ssid[40];
  char pass_v1[20];   // старое поле пароля WiFi (до 19 символов), перенесено в wifi_pass
  char owMapApiKey[60];
  char owCity[40];
  char NTPserver[40];
  char NarodmoonApi[20];
  char NarodmoonApiMD5[40];
  char NarodmoonID[10];
  byte lng;
  byte animdots;
  int GMT;
  boolean dots_switch, seconds_switch,   // dots_switch не используется: «случайная» — вариант анимации точек (v10)
          autoshow_switch, random_autoshow_switch;
  byte nrd_sens[5];
  byte nrd_type_sensor[6];
  byte autoshow_min, autoshow_slots, autoshow_select[6], autoshow_select_sec[7];
  byte anim_change;
  byte anim_change_sec;
  char webPass[32];
  boolean ws2812_enable;
  byte ws2812_anim;
  byte ws2812_brightness;
  byte ws2812_random_sec;
  boolean veml_enable;
  byte ws2812_br_ranges;
  int ws2812_lux_min[4];
  int ws2812_lux_max[4];
  byte ws2812_bright_val[4];
  int nixie_lux_min[6];
  int nixie_lux_max[6];
  byte nixie_bright_val[6];
  boolean ntp_sync_enable;
  int ntp_sync_interval;
  boolean anim_by_mode;
  byte anim_time_mode;
  byte anim_data_mode;
  boolean ap_mode;
  boolean offtime_enable;
  byte offtime_start_h;
  byte offtime_start_m;
  byte offtime_end_h;
  byte offtime_end_m;
  byte nrd_sens_count;
  boolean buzzer_enable;
  byte buzzer_interval;
  unsigned int buzzer_duration;
  boolean alarm_enable;
  byte alarm_hour;
  byte alarm_minute;
  byte alarm_melody_idx;
  byte alarm_duration;
  byte alarm_volume;
  boolean reboot_enable;
  byte reboot_hour;
  byte reboot_minute;
  byte buzzer_volume;
  byte buzzer_melody_idx;
  int ws2812_lux_min_extra[2];
  int ws2812_lux_max_extra[2];
  byte ws2812_bright_val_extra[2];
  byte iv13_dots_anim;   // анимация точек IV-13 / IV-20 / IN-14 (имя прежнее — формат файла настроек)
  // --- новые поля добавляются только в конец: FileData (addWithoutWipe) дописывает их к старому файлу ---
  char wifi_pass[64];                       // пароль WiFi, WPA до 63 символов
  byte bright_auto;                         // 1 — яркость индикаторов по датчику, 0 — ручная
  byte bright_manual;                       // ручная яркость, %
  byte bright_levels;                       // число уровней (2..BRIGHT_MAX_LEVELS)
  byte bright_hyst;                         // гистерезис переключения уровней, %
  uint16_t bright_lux[BRIGHT_MAX_LEVELS];   // нижняя граница уровня, лк (у первого всегда 0)
  byte bright_pct[BRIGHT_MAX_LEVELS];       // яркость уровня, %
  byte cfg_ver;                             // выполненная миграция настроек (CFG_VER)
  // яркость подсветки WS2812 — те же уровни, что у индикаторов (cfg_ver 2)
  byte led_manual;                          // ручная яркость подсветки, %
  byte led_levels;                          // число уровней (2..BRIGHT_MAX_LEVELS)
  byte led_hyst;                            // гистерезис, %
  uint16_t led_lux[BRIGHT_MAX_LEVELS];      // нижняя граница уровня, лк (у первого всегда 0)
  byte led_pct[BRIGHT_MAX_LEVELS];          // яркость уровня, %
  // несколько будильников (cfg_ver 3); прежние alarm_* выше нужны только для миграции
  byte alarm_count;                         // сколько будильников создано (0..ALARM_MAX)
  AlarmCfg alarms[ALARM_MAX];
  // тренировка катодов газоразрядных ламп раз в сутки (cfg_ver 7, cathode_clean.h)
  byte clean_enable;                        // 1 — включена
  byte clean_hour, clean_minute;            // время запуска
  byte clean_minutes;                       // длительность, мин (1..60)
  byte tz_idx;                              // часовой пояс (cfg_ver 8): индекс в TZ_POSIX / UTC±N (clock_logic.h)
  // анимация яркости ламп IN-14 / IN-18 (cfg_ver 11–12, умолчания и пределы — BANIM_* в clock_logic.h)
  byte wave_min;                            // фон, % от общей яркости
  byte wave_dir;                            // не используется (v11: направление волны, перенесено в anim_mode)
  uint16_t wave_attack, wave_decay, wave_step;   // разгорание, затухание, шаг волны между лампами, мс
  byte anim_mode;                           // режим BANIM_* (v13: без «Статично», номера сдвинуты на 1)
  byte anim_peak;                           // пик, % от общей яркости
  byte anim_power;                          // степень затухания · 10
  byte anim_sync;                           // 1 — цифра лампы меняется, когда к ней приходит волна
  byte anim_sensor;                         // v14: 1 — во время анимации яркость по датчику, 0 — ручная
  // сервис управления (cfg_ver 15, cloud.h)
  byte cloud_enable;                        // 1 — подключаться к серверу
  char cloud_host[64];                      // адрес сервера (домен или IP)
  char cloud_key[33];                       // ключ регистрации (выдаёт владелец сервера)
  char cloud_secret[33];                    // пароль этих часов на сервере (128 бит hex, создают сами часы)
  // резервная сеть WiFi (wifi_conn.h); в старых настройках пустая
  char ssid2[40];
  char wifi_pass2[64];
  byte wifi_prio;                           // 0 — сначала основная сеть, 1 — сначала резервная
};
Data mydata;
FileData fd(&LittleFS, "/setting.dat", 'B', &mydata, sizeof(mydata));

// Отложенная запись настроек. Своя отметка времени, чтобы знать момент записи заранее: на время записи
// во флеш программный ШИМ ламп IN-14 / IN-18 переходит в удержание (nixie_driver.h), иначе дисплей моргнёт.
#define SETTINGS_WRITE_DELAY_MS 5000   // = таймаут FileData по умолчанию
void npwmHoldBegin();
void npwmHoldEnd();
volatile bool settingsDirty = false;
volatile uint32_t settingsDirtyAt = 0;

volatile bool cloudSettingsDirty = false;   // сервис управления (cloud.h): отправить настройки на сервер

void settingsChanged()
{
  settingsDirtyAt = millis();
  settingsDirty = true;
  cloudSettingsDirty = true;
}

void settingsWriteNow()
{
  settingsDirty = false;
  npwmHoldBegin();
  fd.updateNow();
  npwmHoldEnd();
}

void settingsTick()
{
  if (settingsDirty && millis() - settingsDirtyAt >= SETTINGS_WRITE_DELAY_MS) settingsWriteNow();
}
GyverPortal ui(&LittleFS);
char webPass[32] = "admin";
bool curReqAuth = false;      // текущий HTTP-запрос пришёл от вошедшего браузера (cookie сессии), см. web_server.h
