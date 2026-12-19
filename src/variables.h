#include <Arduino.h>
#include <NTPClient.h>
#include "time.h"
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <LittleFS.h>
#include <FileData.h>
#include <GyverPortal.h>
#include <MD5.h>
#include <Arduino_JSON.h>
#include <stdarg.h>
#include "SPI.h"
#include "timer2Minim.h"
#include "ws2812_driver.h"
#include "Adafruit_VEML7700.h"
#include "lwip/raw.h"
#include "lwip/ip4.h"
#include "lwip/icmp.h"
#include "lwip/pbuf.h"

#define FORMAT_LITTLEFS_IF_FAILED true
#include <esp_wifi.h>

#define BRIGHT_MAX_LEVELS 8   // максимум уровней яркости индикаторов
#define NAROD_MAX 8           // максимум датчиков narodmon с одного прибора
#define CFG_VER 4             // версия миграции настроек (поле cfg_ver)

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
  boolean dots_switch, seconds_switch, autoshow_switch, random_autoshow_switch;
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
  byte iv13_dots_anim;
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
};
Data mydata;
FileData fd(&LittleFS, "/setting.dat", 'B', &mydata, sizeof(mydata));
GyverPortal ui(&LittleFS);
char webPass[32] = "admin";
bool curReqAuth = false;      // текущий HTTP-запрос пришёл от вошедшего браузера (cookie сессии), см. webui.h

// Журнал для вкладки «Лог»: последние LOG_ENTRIES записей. Отладочные записи анимаций и режимов
// (A, S, D, T) идут только в Serial, пока на вкладке не включено «Подробно» — иначе вытеснят остальные
#define LOG_ENTRIES 50
#define LOG_LINE_LEN 128
struct LogEntry {
  uint32_t time;
  char level;
  char msg[LOG_LINE_LEN];
};
LogEntry log_entries[LOG_ENTRIES];
byte log_write_idx = 0;
byte log_count = 0;
volatile uint32_t log_seq = 0;      // растёт с каждой записью и очисткой (вкладка обновляется только при изменении)
volatile bool log_verbose = false;  // сохранять и отладочные записи
portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;   // log_add вызывают задачи на обоих ядрах

bool logIsDebug(char level) {
  return level == 'A' || level == 'S' || level == 'D' || level == 'T';
}

void log_add(char level, const char* fmt, ...) {
  char buf[LOG_LINE_LEN];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, LOG_LINE_LEN, fmt, args);
  va_end(args);
  uint32_t now = millis();
  Serial.printf("[%lu] %c: %s\n", now, level, buf);
  if (logIsDebug(level) && !log_verbose) return;
  portENTER_CRITICAL(&logMux);
  LogEntry& e = log_entries[log_write_idx];
  e.time = now;
  e.level = level;
  memcpy(e.msg, buf, LOG_LINE_LEN);
  e.msg[LOG_LINE_LEN - 1] = 0;
  log_write_idx = (log_write_idx + 1) % LOG_ENTRIES;
  if (log_count < LOG_ENTRIES) log_count++;
  log_seq++;
  portEXIT_CRITICAL(&logMux);
}

void log_clear() {
  portENTER_CRITICAL(&logMux);
  log_write_idx = 0;
  log_count = 0;
  log_seq++;
  portEXIT_CRITICAL(&logMux);
}

#if !defined(IN_14) && !defined(IN_18) && !defined(IV_13) && !defined(IV_20)
#define IN_14
#endif

#if (defined(IN_14) + defined(IN_18) + defined(IV_13) + defined(IV_20)) > 1
#error "Select only one display variant"
#endif

#ifdef IN_14
#define YOUR_HOSTNAME "IN14-NIXIE" // Имя устройства для отображение в списке подключенных устройств роутера
#endif

#ifdef IN_18
#define YOUR_HOSTNAME "IN18-NIXIE" // Имя устройства для отображение в списке подключенных устройств роутера
#endif

#ifdef IV_13
#define YOUR_HOSTNAME "iv13-clock" // Имя устройства для отображение в списке подключенных устройств роутера
#endif

#ifdef IV_20
#define YOUR_HOSTNAME "iv20-clock" // Имя устройства для отображение в списке подключенных устройств роутера
#endif

#define CS_ON (GPIO.out_w1ts = ((uint32_t)1 << 5))
#define CS_OFF (GPIO.out_w1tc = ((uint32_t)1 << 5))
#define CS_ON_HSPI (GPIO.out_w1ts = ((uint32_t)1 << 15))
#define CS_OFF_HSPI (GPIO.out_w1tc = ((uint32_t)1 << 15))

#define BL 2
#define G 16
#define LE 15
#define LEDS_COUNT 6

#ifdef IN_14
#define LEDS_PIN 4
#endif

#ifdef IN_18
#define LEDS_PIN 16
#endif

#ifdef IV_13
#define LEDS_PIN 27
#endif

#ifdef IV_20
#define LEDS_PIN 4
#endif


#define HSPI_MISO 12
#define HSPI_MOSI 13
#define HSPI_SCLK 14
#define HSPI_SS 15


#define LAMP_DOT_BIT 30
#define LAMP_PLUS_BIT 31
#define LAMP_CELSIUS_BIT 30
#define LAMP_PERCENT_BIT 31
#define num_ranges 6

CRGB leds[LEDS_COUNT];
Adafruit_VEML7700 veml = Adafruit_VEML7700();
bool veml_ok = false;
bool veml_initialized = false;

SPIClass *hspi = NULL;

hw_timer_t *Timer1_Cfg = NULL;
hw_timer_t *ws2812Timer = NULL;
hw_timer_t *vemlTimer = NULL;
volatile uint32_t ws2812_hw_ticks = 0;
TaskHandle_t ws2812TaskHandle = NULL;
TaskHandle_t vemlTaskHandle = NULL;

#if defined(IV_13) || defined(IV_20)
timerMinim DotTimer(500);
#else
timerMinim DotTimer(91);
#endif
timerMinim mooveNixie(100);
timerMinim ChangeCathodeTimer(60);
timerMinim SwitchDisplayTimer(40);
timerMinim SensorSelectTimer(3000);
timerMinim NtpSyncTimer(3600000);
timerMinim OwmUpdateTimer(300000);
timerMinim CoinUpdateTimer(600000);
timerMinim buzzerTimer(150);
timerMinim alarmTimer(100);

#define NOTE_C4  262
#define NOTE_CS4 277
#define NOTE_D4  294
#define NOTE_DS4 311
#define NOTE_E4  330
#define NOTE_F4  349
#define NOTE_FS4 370
#define NOTE_G4  392
#define NOTE_GS4 415
#define NOTE_A4  440
#define NOTE_AS4 466
#define NOTE_B4  494
#define NOTE_C5  523
#define NOTE_CS5 554
#define NOTE_D5  587
#define NOTE_DS5 622
#define NOTE_E5  659
#define NOTE_F5  698
#define NOTE_FS5 740
#define NOTE_G5  784
#define NOTE_GS5 831
#define NOTE_A5  880
#define NOTE_AS5 932
#define NOTE_B5  988
#define NOTE_C6  1047
#define NOTE_CS6 1109
#define NOTE_D6  1175
#define NOTE_DS6 1245
#define NOTE_E6  1319
#define NOTE_F6  1397
#define NOTE_FS6 1480
#define NOTE_G6  1568

struct MelodyNote {
  uint16_t freq;
  uint16_t dur;
};

static const MelodyNote melody_chime[] = {
  {NOTE_C5, 200}, {NOTE_E5, 200}, {NOTE_G5, 200}, {NOTE_C6, 400},
  {0, 120},
  {NOTE_B5, 150}, {NOTE_G5, 150}, {NOTE_E5, 150}, {NOTE_C5, 400},
  {0, 120},
  {NOTE_D5, 150}, {NOTE_G5, 150}, {NOTE_B5, 200},
  {NOTE_G5, 150}, {NOTE_E5, 150}, {NOTE_C5, 300},
  {0, 120},
  {NOTE_E5, 150}, {NOTE_G5, 150}, {NOTE_C6, 300},
  {NOTE_B5, 150}, {NOTE_C6, 150}, {NOTE_G5, 200},
  {NOTE_E5, 200}, {NOTE_C5, 500},
  {0, 0}
};

static const MelodyNote melody_morning[] = {
  {NOTE_E5, 150}, {NOTE_G5, 150}, {NOTE_C6, 200}, {NOTE_E6, 200},
  {NOTE_C6, 150}, {NOTE_G5, 150}, {NOTE_E5, 150}, {NOTE_C5, 300},
  {0, 100},
  {NOTE_D5, 150}, {NOTE_G5, 150}, {NOTE_B5, 200}, {NOTE_D6, 200},
  {NOTE_B5, 150}, {NOTE_G5, 150}, {NOTE_D5, 150}, {NOTE_G5, 300},
  {0, 100},
  {NOTE_C5, 150}, {NOTE_E5, 150}, {NOTE_G5, 150}, {NOTE_C6, 200},
  {NOTE_E6, 300}, {NOTE_D6, 150}, {NOTE_C6, 150},
  {NOTE_G5, 150}, {NOTE_C6, 200}, {NOTE_E5, 200}, {NOTE_C5, 400},
  {0, 0}
};

static const MelodyNote melody_classical[] = {
  {NOTE_G5, 200}, {NOTE_C6, 200}, {NOTE_E6, 200}, {NOTE_C6, 200},
  {NOTE_F5, 150}, {NOTE_A5, 150}, {NOTE_C6, 200}, {NOTE_A5, 150},
  {NOTE_F5, 150}, {NOTE_D5, 300},
  {0, 100},
  {NOTE_E5, 150}, {NOTE_G5, 150}, {NOTE_C6, 200}, {NOTE_G5, 150},
  {NOTE_E5, 150}, {NOTE_C5, 300},
  {0, 100},
  {NOTE_F5, 150}, {NOTE_A5, 150}, {NOTE_D6, 200}, {NOTE_A5, 150},
  {NOTE_F5, 150}, {NOTE_E5, 200}, {NOTE_D5, 200}, {NOTE_C5, 400},
  {0, 0}
};

static const MelodyNote melody_simple[] = {
  {NOTE_C5, 200}, {0, 100},
  {NOTE_E5, 200}, {0, 100},
  {NOTE_G5, 200}, {0, 100},
  {NOTE_C6, 400}, {0, 200},
  {NOTE_G5, 200}, {0, 100},
  {NOTE_E5, 200}, {0, 100},
  {NOTE_C5, 500},
  {0, 0}
};

static const MelodyNote melody_tetris[] = {
  {NOTE_E5, 416}, {NOTE_B4, 208}, {NOTE_C5, 208}, {NOTE_D5, 416},
  {NOTE_C5, 208}, {NOTE_B4, 208}, {NOTE_A4, 416}, {NOTE_A4, 208},
  {NOTE_C5, 208}, {NOTE_E5, 416}, {NOTE_D5, 208}, {NOTE_C5, 208},
  {NOTE_B4, 624}, {NOTE_C5, 208}, {NOTE_D5, 416}, {NOTE_E5, 416},
  {NOTE_C5, 416}, {NOTE_A4, 416}, {NOTE_A4, 416}, {0, 416},
  {0, 208}, {NOTE_D5, 416}, {NOTE_F5, 208}, {NOTE_A5, 416},
  {NOTE_G5, 208}, {NOTE_F5, 208}, {NOTE_E5, 624}, {NOTE_C5, 208},
  {NOTE_E5, 416}, {NOTE_D5, 208}, {NOTE_C5, 208}, {NOTE_B4, 416},
  {NOTE_B4, 208}, {NOTE_C5, 208}, {NOTE_D5, 416}, {NOTE_E5, 416},
  {NOTE_C5, 416}, {NOTE_A4, 416}, {NOTE_A4, 416}, {0, 416},
  {NOTE_E5, 833}, {NOTE_C5, 833}, {NOTE_D5, 833}, {NOTE_B4, 833},
  {NOTE_C5, 833}, {NOTE_A4, 833}, {NOTE_B4, 1666},
  {NOTE_E5, 833}, {NOTE_C5, 833}, {NOTE_D5, 833}, {NOTE_B4, 833},
  {NOTE_C5, 416}, {NOTE_E5, 416}, {NOTE_A5, 833}, {NOTE_GS5, 1666},
  {NOTE_E5, 416}, {NOTE_B4, 208}, {NOTE_C5, 208}, {NOTE_D5, 416},
  {NOTE_C5, 208}, {NOTE_B4, 208}, {NOTE_A4, 416}, {NOTE_A4, 208},
  {NOTE_C5, 208}, {NOTE_E5, 416}, {NOTE_D5, 208}, {NOTE_C5, 208},
  {NOTE_B4, 624}, {NOTE_C5, 208}, {NOTE_D5, 416}, {NOTE_E5, 416},
  {NOTE_C5, 416}, {NOTE_A4, 416}, {NOTE_A4, 416}, {0, 416},
  {0, 208}, {NOTE_D5, 416}, {NOTE_F5, 208}, {NOTE_A5, 416},
  {NOTE_G5, 208}, {NOTE_F5, 208}, {0, 208}, {NOTE_E5, 416},
  {NOTE_C5, 208}, {NOTE_E5, 416}, {NOTE_D5, 208}, {NOTE_C5, 208},
  {0, 208}, {NOTE_B4, 416}, {NOTE_C5, 208}, {NOTE_D5, 416},
  {NOTE_E5, 416}, {0, 208}, {NOTE_C5, 416}, {NOTE_A4, 208},
  {NOTE_A4, 416}, {0, 416},
  {0, 0}
};

static const MelodyNote melody_mario[] = {
  {NOTE_E5, 135}, {0, 15}, {NOTE_E5, 135}, {0, 15},
  {0, 150}, {NOTE_E5, 135}, {0, 15}, {0, 150},
  {NOTE_C5, 135}, {0, 15}, {NOTE_E5, 135}, {0, 15},
  {NOTE_G5, 270}, {0, 30}, {0, 300}, {NOTE_G4, 135},
  {0, 15}, {0, 300}, {NOTE_C5, 405}, {0, 45},
  {NOTE_G4, 135}, {0, 15}, {0, 300}, {NOTE_E4, 405},
  {0, 45}, {NOTE_A4, 270}, {0, 30}, {NOTE_B4, 270},
  {0, 30}, {NOTE_AS4, 135}, {0, 15}, {NOTE_A4, 270},
  {0, 30}, {NOTE_G4, 202}, {0, 23}, {NOTE_E5, 202},
  {0, 23}, {NOTE_G5, 202}, {0, 23}, {NOTE_A5, 270},
  {0, 30}, {NOTE_F5, 135}, {0, 15}, {NOTE_G5, 135},
  {0, 15}, {0, 150}, {NOTE_E5, 270}, {0, 30},
  {NOTE_C5, 135}, {0, 15}, {NOTE_D5, 135}, {0, 15},
  {NOTE_B4, 405}, {0, 45}, {NOTE_C5, 405}, {0, 45},
  {NOTE_G4, 135}, {0, 15}, {0, 300}, {NOTE_E4, 405},
  {0, 45}, {NOTE_A4, 270}, {0, 30}, {NOTE_B4, 270},
  {0, 30}, {NOTE_AS4, 135}, {0, 15}, {NOTE_A4, 270},
  {0, 30}, {NOTE_G4, 202}, {0, 23}, {NOTE_E5, 202},
  {0, 23}, {NOTE_G5, 202}, {0, 23}, {NOTE_A5, 270},
  {0, 30}, {NOTE_F5, 135}, {0, 15}, {NOTE_G5, 135},
  {0, 15}, {0, 150}, {NOTE_E5, 270}, {0, 30},
  {NOTE_C5, 135}, {0, 15}, {NOTE_D5, 135}, {0, 15},
  {NOTE_B4, 405}, {0, 45}, {0, 300}, {NOTE_G5, 135},
  {0, 15}, {NOTE_FS5, 135}, {0, 15}, {NOTE_F5, 135},
  {0, 15}, {NOTE_DS5, 270}, {0, 30}, {NOTE_E5, 135},
  {0, 15}, {0, 150}, {NOTE_GS4, 135}, {0, 15},
  {NOTE_A4, 135}, {0, 15}, {NOTE_C4, 135}, {0, 15},
  {0, 150}, {NOTE_A4, 135}, {0, 15}, {NOTE_C5, 135},
  {0, 15}, {NOTE_D5, 135}, {0, 15}, {0, 300},
  {NOTE_DS5, 270}, {0, 30}, {0, 150}, {NOTE_D5, 405},
  {0, 45}, {NOTE_C5, 540}, {0, 60}, {0, 600},
  {0, 300}, {NOTE_G5, 135}, {0, 15}, {NOTE_FS5, 135},
  {0, 15}, {NOTE_F5, 135}, {0, 15}, {NOTE_DS5, 270},
  {0, 30}, {NOTE_E5, 135}, {0, 15}, {0, 150},
  {NOTE_GS4, 135}, {0, 15}, {NOTE_A4, 135}, {0, 15},
  {NOTE_C4, 135}, {0, 15}, {0, 150}, {NOTE_A4, 135},
  {0, 15}, {NOTE_C5, 135}, {0, 15}, {NOTE_D5, 135},
  {0, 15}, {0, 300}, {NOTE_DS5, 270}, {0, 30},
  {0, 150}, {NOTE_D5, 405}, {0, 45}, {NOTE_C5, 540},
  {0, 60}, {0, 600}, {NOTE_C5, 135}, {0, 15},
  {NOTE_C5, 270}, {0, 30}, {NOTE_C5, 135}, {0, 15},
  {0, 150}, {NOTE_C5, 135}, {0, 15}, {NOTE_D5, 270},
  {0, 30}, {NOTE_E5, 135}, {0, 15}, {NOTE_C5, 270},
  {0, 30}, {NOTE_A4, 135}, {0, 15}, {NOTE_G4, 540},
  {0, 60}, {NOTE_C5, 135}, {0, 15}, {NOTE_C5, 270},
  {0, 30}, {NOTE_C5, 135}, {0, 15}, {0, 150},
  {NOTE_C5, 135}, {0, 15}, {NOTE_D5, 135}, {0, 15},
  {NOTE_E5, 135}, {0, 15}, {0, 1200}, {NOTE_C5, 135},
  {0, 15}, {NOTE_C5, 270}, {0, 30}, {NOTE_C5, 135},
  {0, 15}, {0, 150}, {NOTE_C5, 135}, {0, 15},
  {NOTE_D5, 270}, {0, 30}, {NOTE_E5, 135}, {0, 15},
  {NOTE_C5, 270}, {0, 30}, {NOTE_A4, 135}, {0, 15},
  {NOTE_G4, 540}, {0, 60}, {NOTE_E5, 135}, {0, 15},
  {NOTE_E5, 135}, {0, 15}, {0, 150}, {NOTE_E5, 135},
  {0, 15}, {0, 150}, {NOTE_C5, 135}, {0, 15},
  {NOTE_E5, 270}, {0, 30}, {NOTE_G5, 270}, {0, 30},
  {0, 300}, {NOTE_G4, 270}, {0, 30}, {0, 300},
  {NOTE_C5, 405}, {0, 45}, {NOTE_G4, 135}, {0, 15},
  {0, 300}, {NOTE_E4, 405}, {0, 45}, {NOTE_A4, 270},
  {0, 30}, {NOTE_B4, 270}, {0, 30}, {NOTE_AS4, 135},
  {0, 15}, {NOTE_A4, 270}, {0, 30}, {NOTE_G4, 202},
  {0, 23}, {NOTE_E5, 202}, {0, 23}, {NOTE_G5, 202},
  {0, 23}, {NOTE_A5, 270}, {0, 30}, {NOTE_F5, 135},
  {0, 15}, {NOTE_G5, 135}, {0, 15}, {0, 150},
  {NOTE_E5, 270}, {0, 30}, {NOTE_C5, 135}, {0, 15},
  {NOTE_D5, 135}, {0, 15}, {NOTE_B4, 405}, {0, 45},
  {NOTE_C5, 405}, {0, 45}, {NOTE_G4, 135}, {0, 15},
  {0, 300}, {NOTE_E4, 405}, {0, 45}, {NOTE_A4, 270},
  {0, 30}, {NOTE_B4, 270}, {0, 30}, {NOTE_AS4, 135},
  {0, 15}, {NOTE_A4, 270}, {0, 30}, {NOTE_G4, 202},
  {0, 23}, {NOTE_E5, 202}, {0, 23}, {NOTE_G5, 202},
  {0, 23}, {NOTE_A5, 270}, {0, 30}, {NOTE_F5, 135},
  {0, 15}, {NOTE_G5, 135}, {0, 15}, {0, 150},
  {NOTE_E5, 270}, {0, 30}, {NOTE_C5, 135}, {0, 15},
  {NOTE_D5, 135}, {0, 15}, {NOTE_B4, 405}, {0, 45},
  {NOTE_E5, 135}, {0, 15}, {NOTE_C5, 270}, {0, 30},
  {NOTE_G4, 135}, {0, 15}, {0, 300}, {NOTE_GS4, 270},
  {0, 30}, {NOTE_A4, 135}, {0, 15}, {NOTE_F5, 270},
  {0, 30}, {NOTE_F5, 135}, {0, 15}, {NOTE_A4, 540},
  {0, 60}, {NOTE_D5, 202}, {0, 23}, {NOTE_A5, 202},
  {0, 23}, {NOTE_A5, 202}, {0, 23}, {NOTE_A5, 202},
  {0, 23}, {NOTE_G5, 202}, {0, 23}, {NOTE_F5, 202},
  {0, 23}, {NOTE_E5, 135}, {0, 15}, {NOTE_C5, 270},
  {0, 30}, {NOTE_A4, 135}, {0, 15}, {NOTE_G4, 540},
  {0, 60}, {NOTE_E5, 135}, {0, 15}, {NOTE_C5, 270},
  {0, 30}, {NOTE_G4, 135}, {0, 15}, {0, 300},
  {NOTE_GS4, 270}, {0, 30}, {NOTE_A4, 135}, {0, 15},
  {NOTE_F5, 270}, {0, 30}, {NOTE_F5, 135}, {0, 15},
  {NOTE_A4, 540}, {0, 60}, {NOTE_B4, 135}, {0, 15},
  {NOTE_F5, 270}, {0, 30}, {NOTE_F5, 135}, {0, 15},
  {NOTE_F5, 202}, {0, 23}, {NOTE_E5, 202}, {0, 23},
  {NOTE_D5, 202}, {0, 23}, {NOTE_C5, 135}, {0, 15},
  {NOTE_E4, 270}, {0, 30}, {NOTE_E4, 135}, {0, 15},
  {NOTE_C4, 540}, {0, 60}, {NOTE_E5, 135}, {0, 15},
  {NOTE_C5, 270}, {0, 30}, {NOTE_G4, 135}, {0, 15},
  {0, 300}, {NOTE_GS4, 270}, {0, 30}, {NOTE_A4, 135},
  {0, 15}, {NOTE_F5, 270}, {0, 30}, {NOTE_F5, 135},
  {0, 15}, {NOTE_A4, 540}, {0, 60}, {NOTE_D5, 202},
  {0, 23}, {NOTE_A5, 202}, {0, 23}, {NOTE_A5, 202},
  {0, 23}, {NOTE_A5, 202}, {0, 23}, {NOTE_G5, 202},
  {0, 23}, {NOTE_F5, 202}, {0, 23}, {NOTE_E5, 135},
  {0, 15}, {NOTE_C5, 270}, {0, 30}, {NOTE_A4, 135},
  {0, 15}, {NOTE_G4, 540}, {0, 60}, {NOTE_E5, 135},
  {0, 15}, {NOTE_C5, 270}, {0, 30}, {NOTE_G4, 135},
  {0, 15}, {0, 300}, {NOTE_GS4, 270}, {0, 30},
  {NOTE_A4, 135}, {0, 15}, {NOTE_F5, 270}, {0, 30},
  {NOTE_F5, 135}, {0, 15}, {NOTE_A4, 540}, {0, 60},
  {NOTE_B4, 135}, {0, 15}, {NOTE_F5, 270}, {0, 30},
  {NOTE_F5, 135}, {0, 15}, {NOTE_F5, 202}, {0, 23},
  {NOTE_E5, 202}, {0, 23}, {NOTE_D5, 202}, {0, 23},
  {NOTE_C5, 135}, {0, 15}, {NOTE_E4, 270}, {0, 30},
  {NOTE_E4, 135}, {0, 15}, {NOTE_C4, 540}, {0, 60},
  {NOTE_C5, 135}, {0, 15}, {NOTE_C5, 270}, {0, 30},
  {NOTE_C5, 135}, {0, 15}, {0, 150}, {NOTE_C5, 135},
  {0, 15}, {NOTE_D5, 135}, {0, 15}, {NOTE_E5, 135},
  {0, 15}, {0, 1200}, {NOTE_C5, 135}, {0, 15},
  {NOTE_C5, 270}, {0, 30}, {NOTE_C5, 135}, {0, 15},
  {0, 150}, {NOTE_C5, 135}, {0, 15}, {NOTE_D5, 270},
  {0, 30}, {NOTE_E5, 135}, {0, 15}, {NOTE_C5, 270},
  {0, 30}, {NOTE_A4, 135}, {0, 15}, {NOTE_G4, 540},
  {0, 60}, {NOTE_E5, 135}, {0, 15}, {NOTE_E5, 135},
  {0, 15}, {0, 150}, {NOTE_E5, 135}, {0, 15},
  {0, 150}, {NOTE_C5, 135}, {0, 15}, {NOTE_E5, 270},
  {0, 30}, {NOTE_G5, 270}, {0, 30}, {0, 300},
  {NOTE_G4, 270}, {0, 30}, {0, 300}, {NOTE_E5, 135},
  {0, 15}, {NOTE_C5, 270}, {0, 30}, {NOTE_G4, 135},
  {0, 15}, {0, 300}, {NOTE_GS4, 270}, {0, 30},
  {NOTE_A4, 135}, {0, 15}, {NOTE_F5, 270}, {0, 30},
  {NOTE_F5, 135}, {0, 15}, {NOTE_A4, 540}, {0, 60},
  {NOTE_D5, 202}, {0, 23}, {NOTE_A5, 202}, {0, 23},
  {NOTE_A5, 202}, {0, 23}, {NOTE_A5, 202}, {0, 23},
  {NOTE_G5, 202}, {0, 23}, {NOTE_F5, 202}, {0, 23},
  {NOTE_E5, 135}, {0, 15}, {NOTE_C5, 270}, {0, 30},
  {NOTE_A4, 135}, {0, 15}, {NOTE_G4, 540}, {0, 60},
  {NOTE_E5, 135}, {0, 15}, {NOTE_C5, 270}, {0, 30},
  {NOTE_G4, 135}, {0, 15}, {0, 300}, {NOTE_GS4, 270},
  {0, 30}, {NOTE_A4, 135}, {0, 15}, {NOTE_F5, 270},
  {0, 30}, {NOTE_F5, 135}, {0, 15}, {NOTE_A4, 540},
  {0, 60}, {NOTE_B4, 135}, {0, 15}, {NOTE_F5, 270},
  {0, 30}, {NOTE_F5, 135}, {0, 15}, {NOTE_F5, 202},
  {0, 23}, {NOTE_E5, 202}, {0, 23}, {NOTE_D5, 202},
  {0, 23}, {NOTE_C5, 135}, {0, 15}, {NOTE_E4, 270},
  {0, 30}, {NOTE_E4, 135}, {0, 15}, {NOTE_C4, 540},
  {0, 60}, {NOTE_C5, 405}, {0, 45}, {NOTE_G4, 405},
  {0, 45}, {NOTE_E4, 270}, {0, 30}, {NOTE_A4, 202},
  {0, 23}, {NOTE_B4, 202}, {0, 23}, {NOTE_A4, 202},
  {0, 23}, {NOTE_GS4, 202}, {0, 23}, {NOTE_AS4, 202},
  {0, 23}, {NOTE_GS4, 202}, {0, 23}, {NOTE_G4, 135},
  {0, 15}, {NOTE_D4, 135}, {0, 15}, {NOTE_E4, 810},
  {0, 90},
  {0, 0}
};

static const MelodyNote melody_imperial[] = {
  {NOTE_A4, 675}, {0, 75}, {NOTE_A4, 675}, {0, 75},
  {NOTE_A4, 112}, {0, 13}, {NOTE_A4, 112}, {0, 13},
  {NOTE_A4, 112}, {0, 13}, {NOTE_A4, 112}, {0, 13},
  {NOTE_F4, 225}, {0, 25}, {0, 250}, {NOTE_A4, 675},
  {0, 75}, {NOTE_A4, 675}, {0, 75}, {NOTE_A4, 112},
  {0, 13}, {NOTE_A4, 112}, {0, 13}, {NOTE_A4, 112},
  {0, 13}, {NOTE_A4, 112}, {0, 13}, {NOTE_F4, 225},
  {0, 25}, {0, 250}, {NOTE_A4, 450}, {0, 50},
  {NOTE_A4, 450}, {0, 50}, {NOTE_A4, 450}, {0, 50},
  {NOTE_F4, 337}, {0, 38}, {NOTE_C5, 112}, {0, 13},
  {NOTE_A4, 450}, {0, 50}, {NOTE_F4, 337}, {0, 38},
  {NOTE_C5, 112}, {0, 13}, {NOTE_A4, 900}, {0, 100},
  {NOTE_E5, 450}, {0, 50}, {NOTE_E5, 450}, {0, 50},
  {NOTE_E5, 450}, {0, 50}, {NOTE_F5, 337}, {0, 38},
  {NOTE_C5, 112}, {0, 13}, {NOTE_A4, 450}, {0, 50},
  {NOTE_F4, 337}, {0, 38}, {NOTE_C5, 112}, {0, 13},
  {NOTE_A4, 900}, {0, 100}, {NOTE_A5, 450}, {0, 50},
  {NOTE_A4, 337}, {0, 38}, {NOTE_A4, 112}, {0, 13},
  {NOTE_A5, 450}, {0, 50}, {NOTE_GS5, 337}, {0, 38},
  {NOTE_G5, 112}, {0, 13}, {NOTE_DS5, 112}, {0, 13},
  {NOTE_D5, 112}, {0, 13}, {NOTE_DS5, 225}, {0, 25},
  {0, 250}, {NOTE_A4, 225}, {0, 25}, {NOTE_DS5, 450},
  {0, 50}, {NOTE_D5, 337}, {0, 38}, {NOTE_CS5, 112},
  {0, 13}, {NOTE_C5, 112}, {0, 13}, {NOTE_B4, 112},
  {0, 13}, {NOTE_C5, 112}, {0, 13}, {0, 250},
  {NOTE_F4, 225}, {0, 25}, {NOTE_GS4, 450}, {0, 50},
  {NOTE_F4, 337}, {0, 38}, {NOTE_A4, 168}, {0, 19},
  {NOTE_C5, 450}, {0, 50}, {NOTE_A4, 337}, {0, 38},
  {NOTE_C5, 112}, {0, 13}, {NOTE_E5, 900}, {0, 100},
  {NOTE_A5, 450}, {0, 50}, {NOTE_A4, 337}, {0, 38},
  {NOTE_A4, 112}, {0, 13}, {NOTE_A5, 450}, {0, 50},
  {NOTE_GS5, 337}, {0, 38}, {NOTE_G5, 112}, {0, 13},
  {NOTE_DS5, 112}, {0, 13}, {NOTE_D5, 112}, {0, 13},
  {NOTE_DS5, 225}, {0, 25}, {0, 250}, {NOTE_A4, 225},
  {0, 25}, {NOTE_DS5, 450}, {0, 50}, {NOTE_D5, 337},
  {0, 38}, {NOTE_CS5, 112}, {0, 13}, {NOTE_C5, 112},
  {0, 13}, {NOTE_B4, 112}, {0, 13}, {NOTE_C5, 112},
  {0, 13}, {0, 250}, {NOTE_F4, 225}, {0, 25},
  {NOTE_GS4, 450}, {0, 50}, {NOTE_F4, 337}, {0, 38},
  {NOTE_A4, 168}, {0, 19}, {NOTE_A4, 450}, {0, 50},
  {NOTE_F4, 337}, {0, 38}, {NOTE_C5, 112}, {0, 13},
  {NOTE_A4, 900}, {0, 100},
  {0, 0}
};

static const MelodyNote melody_takeonme[] = {
  {NOTE_FS5, 192}, {0, 22}, {NOTE_FS5, 192}, {0, 22},
  {NOTE_D5, 192}, {0, 22}, {NOTE_B4, 192}, {0, 22},
  {0, 214}, {NOTE_B4, 192}, {0, 22}, {0, 214},
  {NOTE_E5, 192}, {0, 22}, {0, 214}, {NOTE_E5, 192},
  {0, 22}, {0, 214}, {NOTE_E5, 192}, {0, 22},
  {NOTE_GS5, 192}, {0, 22}, {NOTE_GS5, 192}, {0, 22},
  {NOTE_A5, 192}, {0, 22}, {NOTE_B5, 192}, {0, 22},
  {NOTE_A5, 192}, {0, 22}, {NOTE_A5, 192}, {0, 22},
  {NOTE_A5, 192}, {0, 22}, {NOTE_E5, 192}, {0, 22},
  {0, 214}, {NOTE_D5, 192}, {0, 22}, {0, 214},
  {NOTE_FS5, 192}, {0, 22}, {0, 214}, {NOTE_FS5, 192},
  {0, 22}, {0, 214}, {NOTE_FS5, 192}, {0, 22},
  {NOTE_E5, 192}, {0, 22}, {NOTE_E5, 192}, {0, 22},
  {NOTE_FS5, 192}, {0, 22}, {NOTE_E5, 192}, {0, 22},
  {NOTE_FS5, 192}, {0, 22}, {NOTE_FS5, 192}, {0, 22},
  {NOTE_D5, 192}, {0, 22}, {NOTE_B4, 192}, {0, 22},
  {0, 214}, {NOTE_B4, 192}, {0, 22}, {0, 214},
  {NOTE_E5, 192}, {0, 22}, {0, 214}, {NOTE_E5, 192},
  {0, 22}, {0, 214}, {NOTE_E5, 192}, {0, 22},
  {NOTE_GS5, 192}, {0, 22}, {NOTE_GS5, 192}, {0, 22},
  {NOTE_A5, 192}, {0, 22}, {NOTE_B5, 192}, {0, 22},
  {NOTE_A5, 192}, {0, 22}, {NOTE_A5, 192}, {0, 22},
  {NOTE_A5, 192}, {0, 22}, {NOTE_E5, 192}, {0, 22},
  {0, 214}, {NOTE_D5, 192}, {0, 22}, {0, 214},
  {NOTE_FS5, 192}, {0, 22}, {0, 214}, {NOTE_FS5, 192},
  {0, 22}, {0, 214}, {NOTE_FS5, 192}, {0, 22},
  {NOTE_E5, 192}, {0, 22}, {NOTE_E5, 192}, {0, 22},
  {NOTE_FS5, 192}, {0, 22}, {NOTE_E5, 192}, {0, 22},
  {NOTE_FS5, 192}, {0, 22}, {NOTE_FS5, 192}, {0, 22},
  {NOTE_D5, 192}, {0, 22}, {NOTE_B4, 192}, {0, 22},
  {0, 214}, {NOTE_B4, 192}, {0, 22}, {0, 214},
  {NOTE_E5, 192}, {0, 22}, {0, 214}, {NOTE_E5, 192},
  {0, 22}, {0, 214}, {NOTE_E5, 192}, {0, 22},
  {NOTE_GS5, 192}, {0, 22}, {NOTE_GS5, 192}, {0, 22},
  {NOTE_A5, 192}, {0, 22}, {NOTE_B5, 192}, {0, 22},
  {NOTE_A5, 192}, {0, 22}, {NOTE_A5, 192}, {0, 22},
  {NOTE_A5, 192}, {0, 22}, {NOTE_E5, 192}, {0, 22},
  {0, 214}, {NOTE_D5, 192}, {0, 22}, {0, 214},
  {NOTE_FS5, 192}, {0, 22}, {0, 214}, {NOTE_FS5, 192},
  {0, 22}, {0, 214}, {NOTE_FS5, 192}, {0, 22},
  {NOTE_E5, 192}, {0, 22}, {NOTE_E5, 192}, {0, 22},
  {NOTE_FS5, 192}, {0, 22}, {NOTE_E5, 192}, {0, 22},
  {0, 0}
};

static const MelodyNote melody_nokia[] = {
  {NOTE_E6, 180}, {NOTE_D6, 180}, {NOTE_FS5, 360}, {NOTE_GS5, 360},
  {NOTE_CS6, 180}, {NOTE_B5, 180}, {NOTE_D5, 360}, {NOTE_E5, 360},
  {NOTE_B5, 180}, {NOTE_A5, 180}, {NOTE_CS5, 360}, {NOTE_E5, 360},
  {NOTE_A5, 720},
  {0, 0}
};

static const MelodyNote melody_starwars[] = {
  {NOTE_F5, 180}, {0, 40}, {NOTE_F5, 180}, {0, 40}, {NOTE_F5, 180}, {0, 80},
  {NOTE_AS5, 700}, {0, 80}, {NOTE_F6, 700}, {0, 80},
  {NOTE_DS6, 180}, {0, 40}, {NOTE_D6, 180}, {0, 40}, {NOTE_C6, 180}, {0, 80},
  {NOTE_AS5, 800}, {0, 120},
  {NOTE_F6, 350}, {0, 60},
  {NOTE_DS6, 180}, {0, 40}, {NOTE_D6, 180}, {0, 40}, {NOTE_C6, 180}, {0, 80},
  {NOTE_AS5, 800}, {0, 120},
  {NOTE_F6, 350}, {0, 60},
  {NOTE_DS6, 180}, {0, 40}, {NOTE_D6, 180}, {0, 40}, {NOTE_DS6, 180}, {0, 80},
  {NOTE_C6, 1000},
  {0, 0}
};

static const MelodyNote melody_jingle[] = {
  {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 360}, {0, 120},
  {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 360}, {0, 120},
  {NOTE_E5, 180}, {0, 40}, {NOTE_G5, 180}, {0, 40}, {NOTE_C5, 260}, {0, 40},
  {NOTE_D5, 260}, {0, 40}, {NOTE_E5, 720}, {0, 120},
  {NOTE_F5, 180}, {0, 40}, {NOTE_F5, 180}, {0, 40}, {NOTE_F5, 180}, {0, 40},
  {NOTE_F5, 180}, {0, 40}, {NOTE_F5, 360}, {0, 80},
  {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 180}, {0, 40},
  {NOTE_E5, 180}, {0, 80}, {NOTE_D5, 180}, {0, 40}, {NOTE_D5, 180}, {0, 40},
  {NOTE_E5, 180}, {0, 40}, {NOTE_D5, 360}, {0, 80}, {NOTE_G5, 720}, {0, 160},
  {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 360}, {0, 120},
  {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 360}, {0, 120},
  {NOTE_E5, 180}, {0, 40}, {NOTE_G5, 180}, {0, 40}, {NOTE_C5, 260}, {0, 40},
  {NOTE_D5, 260}, {0, 40}, {NOTE_E5, 720}, {0, 120},
  {NOTE_F5, 180}, {0, 40}, {NOTE_F5, 180}, {0, 40}, {NOTE_F5, 180}, {0, 40},
  {NOTE_F5, 180}, {0, 40}, {NOTE_F5, 360}, {0, 80},
  {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 180}, {0, 40}, {NOTE_E5, 180}, {0, 40},
  {NOTE_E5, 180}, {0, 80}, {NOTE_G5, 180}, {0, 40}, {NOTE_G5, 180}, {0, 40},
  {NOTE_F5, 180}, {0, 40}, {NOTE_D5, 360}, {0, 80}, {NOTE_C5, 720},
  {0, 0}
};

// Горн: побудка на трубе (своя, ноты горна соль — до — ми — соль)
static const MelodyNote melody_bugle[] = {
  {NOTE_G5, 85}, {0, 25}, {NOTE_C6, 195}, {0, 25}, {NOTE_E6, 85}, {0, 25},
  {NOTE_C6, 85}, {0, 25}, {NOTE_G5, 195}, {0, 25}, {NOTE_C6, 85}, {0, 25},
  {NOTE_E6, 85}, {0, 25}, {NOTE_C6, 195}, {0, 25}, {NOTE_G5, 85}, {0, 25},
  {NOTE_C6, 85}, {0, 25}, {NOTE_E6, 195}, {0, 25}, {NOTE_C6, 85}, {0, 25},
  {NOTE_E6, 85}, {0, 25}, {NOTE_G6, 305}, {0, 25}, {0, 220}, {NOTE_E6, 85},
  {0, 25}, {NOTE_C6, 85}, {0, 25}, {NOTE_G5, 195}, {0, 25}, {NOTE_C6, 85},
  {0, 25}, {NOTE_E6, 85}, {0, 25}, {NOTE_C6, 195}, {0, 25}, {NOTE_G5, 85},
  {0, 25}, {NOTE_C6, 85}, {0, 25}, {NOTE_E6, 85}, {0, 25}, {NOTE_C6, 85},
  {0, 25}, {NOTE_G5, 85}, {0, 25}, {NOTE_E6, 85}, {0, 25}, {NOTE_C6, 415},
  {0, 25},
  {0, 0}
};

// Ода к радости (Бетховен, 9-я симфония)
static const MelodyNote melody_joy[] = {
  {NOTE_E5, 275}, {0, 25}, {NOTE_E5, 275}, {0, 25}, {NOTE_F5, 275}, {0, 25},
  {NOTE_G5, 275}, {0, 25}, {NOTE_G5, 275}, {0, 25}, {NOTE_F5, 275}, {0, 25},
  {NOTE_E5, 275}, {0, 25}, {NOTE_D5, 275}, {0, 25}, {NOTE_C5, 275}, {0, 25},
  {NOTE_C5, 275}, {0, 25}, {NOTE_D5, 275}, {0, 25}, {NOTE_E5, 275}, {0, 25},
  {NOTE_E5, 425}, {0, 25}, {NOTE_D5, 125}, {0, 25}, {NOTE_D5, 575}, {0, 25},
  {NOTE_E5, 275}, {0, 25}, {NOTE_E5, 275}, {0, 25}, {NOTE_F5, 275}, {0, 25},
  {NOTE_G5, 275}, {0, 25}, {NOTE_G5, 275}, {0, 25}, {NOTE_F5, 275}, {0, 25},
  {NOTE_E5, 275}, {0, 25}, {NOTE_D5, 275}, {0, 25}, {NOTE_C5, 275}, {0, 25},
  {NOTE_C5, 275}, {0, 25}, {NOTE_D5, 275}, {0, 25}, {NOTE_E5, 275}, {0, 25},
  {NOTE_D5, 425}, {0, 25}, {NOTE_C5, 125}, {0, 25}, {NOTE_C5, 575}, {0, 25},
  {NOTE_D5, 275}, {0, 25}, {NOTE_D5, 275}, {0, 25}, {NOTE_E5, 275}, {0, 25},
  {NOTE_C5, 275}, {0, 25}, {NOTE_D5, 275}, {0, 25}, {NOTE_E5, 125}, {0, 25},
  {NOTE_F5, 125}, {0, 25}, {NOTE_E5, 275}, {0, 25}, {NOTE_C5, 275}, {0, 25},
  {NOTE_D5, 275}, {0, 25}, {NOTE_E5, 125}, {0, 25}, {NOTE_F5, 125}, {0, 25},
  {NOTE_E5, 275}, {0, 25}, {NOTE_D5, 275}, {0, 25}, {NOTE_C5, 275}, {0, 25},
  {NOTE_D5, 275}, {0, 25}, {NOTE_G4, 575}, {0, 25}, {NOTE_E5, 275}, {0, 25},
  {NOTE_E5, 275}, {0, 25}, {NOTE_F5, 275}, {0, 25}, {NOTE_G5, 275}, {0, 25},
  {NOTE_G5, 275}, {0, 25}, {NOTE_F5, 275}, {0, 25}, {NOTE_E5, 275}, {0, 25},
  {NOTE_D5, 275}, {0, 25}, {NOTE_C5, 275}, {0, 25}, {NOTE_C5, 275}, {0, 25},
  {NOTE_D5, 275}, {0, 25}, {NOTE_E5, 275}, {0, 25}, {NOTE_D5, 425}, {0, 25},
  {NOTE_C5, 125}, {0, 25}, {NOTE_C5, 575}, {0, 25},
  {0, 0}
};

// К Элизе (Бетховен)
static const MelodyNote melody_elise[] = {
  {NOTE_E6, 125}, {0, 25}, {NOTE_DS6, 125}, {0, 25}, {NOTE_E6, 125}, {0, 25},
  {NOTE_DS6, 125}, {0, 25}, {NOTE_E6, 125}, {0, 25}, {NOTE_B5, 125}, {0, 25},
  {NOTE_D6, 125}, {0, 25}, {NOTE_C6, 125}, {0, 25}, {NOTE_A5, 275}, {0, 25},
  {0, 150}, {NOTE_C5, 125}, {0, 25}, {NOTE_E5, 125}, {0, 25}, {NOTE_A5, 125},
  {0, 25}, {NOTE_B5, 275}, {0, 25}, {0, 150}, {NOTE_E5, 125}, {0, 25},
  {NOTE_GS5, 125}, {0, 25}, {NOTE_B5, 125}, {0, 25}, {NOTE_C6, 275}, {0, 25},
  {0, 150}, {NOTE_E5, 125}, {0, 25}, {NOTE_E6, 125}, {0, 25}, {NOTE_DS6, 125},
  {0, 25}, {NOTE_E6, 125}, {0, 25}, {NOTE_DS6, 125}, {0, 25}, {NOTE_E6, 125},
  {0, 25}, {NOTE_B5, 125}, {0, 25}, {NOTE_D6, 125}, {0, 25}, {NOTE_C6, 125},
  {0, 25}, {NOTE_A5, 275}, {0, 25}, {0, 150}, {NOTE_C5, 125}, {0, 25},
  {NOTE_E5, 125}, {0, 25}, {NOTE_A5, 125}, {0, 25}, {NOTE_B5, 275}, {0, 25},
  {0, 150}, {NOTE_E5, 125}, {0, 25}, {NOTE_C6, 125}, {0, 25}, {NOTE_B5, 125},
  {0, 25}, {NOTE_A5, 575}, {0, 25},
  {0, 0}
};

// Турецкий марш (Моцарт)
static const MelodyNote melody_turkish[] = {
  {NOTE_B4, 105}, {0, 25}, {NOTE_A4, 105}, {0, 25}, {NOTE_GS4, 105}, {0, 25},
  {NOTE_A4, 105}, {0, 25}, {NOTE_C5, 495}, {0, 25}, {NOTE_D5, 105}, {0, 25},
  {NOTE_C5, 105}, {0, 25}, {NOTE_B4, 105}, {0, 25}, {NOTE_C5, 105}, {0, 25},
  {NOTE_E5, 495}, {0, 25}, {NOTE_F5, 105}, {0, 25}, {NOTE_E5, 105}, {0, 25},
  {NOTE_DS5, 105}, {0, 25}, {NOTE_E5, 105}, {0, 25}, {NOTE_B5, 105}, {0, 25},
  {NOTE_A5, 105}, {0, 25}, {NOTE_GS5, 105}, {0, 25}, {NOTE_A5, 105}, {0, 25},
  {NOTE_B5, 105}, {0, 25}, {NOTE_A5, 105}, {0, 25}, {NOTE_GS5, 105}, {0, 25},
  {NOTE_A5, 105}, {0, 25}, {NOTE_C6, 495}, {0, 25}, {NOTE_A5, 235}, {0, 25},
  {NOTE_C6, 235}, {0, 25}, {NOTE_B5, 235}, {0, 25}, {NOTE_A5, 235}, {0, 25},
  {NOTE_G5, 235}, {0, 25}, {NOTE_A5, 235}, {0, 25}, {NOTE_B5, 235}, {0, 25},
  {NOTE_A5, 235}, {0, 25}, {NOTE_G5, 235}, {0, 25}, {NOTE_A5, 235}, {0, 25},
  {NOTE_B5, 235}, {0, 25}, {NOTE_A5, 235}, {0, 25}, {NOTE_G5, 235}, {0, 25},
  {NOTE_FS5, 235}, {0, 25}, {NOTE_E5, 495}, {0, 25},
  {0, 0}
};

// Канкан (Оффенбах)
static const MelodyNote melody_cancan[] = {
  {NOTE_C5, 295}, {0, 25}, {NOTE_D5, 135}, {0, 25}, {NOTE_F5, 135}, {0, 25},
  {NOTE_E5, 135}, {0, 25}, {NOTE_D5, 135}, {0, 25}, {NOTE_G5, 295}, {0, 25},
  {NOTE_G5, 295}, {0, 25}, {NOTE_G5, 135}, {0, 25}, {NOTE_A5, 135}, {0, 25},
  {NOTE_E5, 135}, {0, 25}, {NOTE_F5, 135}, {0, 25}, {NOTE_D5, 295}, {0, 25},
  {NOTE_D5, 295}, {0, 25}, {NOTE_D5, 135}, {0, 25}, {NOTE_F5, 135}, {0, 25},
  {NOTE_E5, 135}, {0, 25}, {NOTE_D5, 135}, {0, 25}, {NOTE_C5, 135}, {0, 25},
  {NOTE_C6, 135}, {0, 25}, {NOTE_B5, 135}, {0, 25}, {NOTE_A5, 135}, {0, 25},
  {NOTE_G5, 135}, {0, 25}, {NOTE_F5, 135}, {0, 25}, {NOTE_E5, 135}, {0, 25},
  {NOTE_D5, 135}, {0, 25}, {NOTE_C5, 295}, {0, 25}, {NOTE_D5, 135}, {0, 25},
  {NOTE_F5, 135}, {0, 25}, {NOTE_E5, 135}, {0, 25}, {NOTE_D5, 135}, {0, 25},
  {NOTE_G5, 295}, {0, 25}, {NOTE_G5, 295}, {0, 25}, {NOTE_G5, 135}, {0, 25},
  {NOTE_A5, 135}, {0, 25}, {NOTE_E5, 135}, {0, 25}, {NOTE_F5, 135}, {0, 25},
  {NOTE_D5, 295}, {0, 25}, {NOTE_D5, 295}, {0, 25}, {NOTE_D5, 135}, {0, 25},
  {NOTE_F5, 135}, {0, 25}, {NOTE_E5, 135}, {0, 25}, {NOTE_D5, 135}, {0, 25},
  {NOTE_C5, 135}, {0, 25}, {NOTE_G5, 135}, {0, 25}, {NOTE_D5, 135}, {0, 25},
  {NOTE_E5, 135}, {0, 25}, {NOTE_C5, 615}, {0, 25},
  {0, 0}
};

// Утро (Григ, «Пер Гюнт»)
static const MelodyNote melody_grieg[] = {
  {NOTE_G5, 415}, {0, 25}, {NOTE_E5, 195}, {0, 25}, {NOTE_D5, 195}, {0, 25},
  {NOTE_C5, 195}, {0, 25}, {NOTE_D5, 195}, {0, 25}, {NOTE_E5, 195}, {0, 25},
  {NOTE_G5, 415}, {0, 25}, {NOTE_E5, 195}, {0, 25}, {NOTE_D5, 195}, {0, 25},
  {NOTE_C5, 195}, {0, 25}, {NOTE_D5, 195}, {0, 25}, {NOTE_E5, 195}, {0, 25},
  {NOTE_D5, 195}, {0, 25}, {NOTE_E5, 195}, {0, 25}, {NOTE_G5, 415}, {0, 25},
  {NOTE_E5, 195}, {0, 25}, {NOTE_G5, 195}, {0, 25}, {NOTE_A5, 415}, {0, 25},
  {NOTE_E5, 195}, {0, 25}, {NOTE_A5, 195}, {0, 25}, {NOTE_G5, 415}, {0, 25},
  {NOTE_E5, 195}, {0, 25}, {NOTE_D5, 195}, {0, 25}, {NOTE_C5, 855}, {0, 25},
  {0, 0}
};

// Рассвет (своя): аккорды вверх — до, ре, ми, фа, соль — и возвращение к до
static const MelodyNote melody_dawn[] = {
  {NOTE_C5, 155}, {0, 25}, {NOTE_E5, 155}, {0, 25}, {NOTE_G5, 155}, {0, 25},
  {NOTE_C6, 335}, {0, 25}, {0, 180}, {NOTE_D5, 155}, {0, 25}, {NOTE_F5, 155},
  {0, 25}, {NOTE_A5, 155}, {0, 25}, {NOTE_D6, 335}, {0, 25}, {0, 180},
  {NOTE_E5, 155}, {0, 25}, {NOTE_G5, 155}, {0, 25}, {NOTE_B5, 155}, {0, 25},
  {NOTE_E6, 335}, {0, 25}, {0, 180}, {NOTE_F5, 155}, {0, 25}, {NOTE_A5, 155},
  {0, 25}, {NOTE_C6, 155}, {0, 25}, {NOTE_F6, 335}, {0, 25}, {0, 180},
  {NOTE_G5, 155}, {0, 25}, {NOTE_B5, 155}, {0, 25}, {NOTE_D6, 155}, {0, 25},
  {NOTE_G6, 515}, {0, 25}, {NOTE_E6, 155}, {0, 25}, {NOTE_C6, 155}, {0, 25},
  {NOTE_G5, 155}, {0, 25}, {NOTE_E6, 335}, {0, 25}, {NOTE_D6, 155}, {0, 25},
  {NOTE_B5, 155}, {0, 25}, {NOTE_G5, 155}, {0, 25}, {NOTE_D6, 335}, {0, 25},
  {NOTE_C6, 695}, {0, 25},
  {0, 0}
};

#define MELODY_COUNT 18

static const MelodyNote* const melodies[MELODY_COUNT] = {
  melody_chime,
  melody_morning,
  melody_classical,
  melody_simple,
  melody_tetris,
  melody_mario,
  melody_imperial,
  melody_takeonme,
  melody_nokia,
  melody_starwars,
  melody_jingle,
  melody_bugle,
  melody_joy,
  melody_elise,
  melody_turkish,
  melody_cancan,
  melody_grieg,
  melody_dawn
};

enum AlarmState : byte { ALARM_IDLE, ALARM_PLAYING, ALARM_DONE };
volatile AlarmState alarm_state = ALARM_IDLE;
volatile byte alarm_test_cmd = 0;   // проверка из веб-интерфейса: N — играть будильник N (1..ALARM_MAX), 0xFF — стоп (выполняет loop2)
byte alarm_active = 0;              // какой будильник играет
byte alarm_play_melody = 0, alarm_play_volume = 100, alarm_play_duration = 30;   // его настройки на время игры
byte alarm_trig_h = 255, alarm_trig_m = 255;   // минута срабатывания (чтобы не запустить повторно в ту же минуту)
volatile byte buzzer_test_cmd = 0;  // проверка сигнала зуммера: 1 — старт, 2 — стоп (выполняет loop2)
volatile bool buzzer_testing = false;
uint32_t buzzer_test_start = 0;
uint16_t alarm_note_idx = 0;
volatile unsigned long alarm_start_ms = 0;
volatile unsigned long alarm_note_start_ms = 0;
volatile unsigned long loop2_heartbeat_ms = 0;

// Определение NTP-клиента для получения времени
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP,"pool.ntp.org", 7);//"pool.ntp.org"

typedef struct {
   const uint16_t min;
   const uint16_t max;
} Range;

//Диапазон значений VEML7700
//Значения яркости газоразрядных индикаторов
#ifdef IN_14
uint8_t brigh_values[num_ranges] = {60, 80, 110, 150, 200, 255};
#endif
#ifdef IN_18
uint8_t brigh_values[num_ranges] = {15, 40, 80, 150, 200, 255};
#endif
#if defined(IV_13) || defined(IV_20)
uint8_t brigh_values[num_ranges] = {25, 50, 95, 155, 205, 255};
#endif
static const int spiClk = 500000; // 1 MHz
int second, minute, hour, newsecond, newminute, newhour, dayOfMonth, month, year, old_second, old_minute, old_hour;
int Nixie[40];       // цифры, которые должны показать индикаторы (0-10)
int NixieBuffer[40]; // цифры, которые должны показать индикаторы (0-10)

#ifdef IN_14
//                           0                1                2               3               4               5               6               7               8               9
int32_t masshv5522[] = {0b000000010000, 0b000010000000, 0b000100000000, 0b001000000000, 0b010000000000, 0b100000000000, 0b000000000001, 0b000000000010, 0b000000000100, 0b000000001000, 0b000000000000};
#endif

#ifdef IN_18
 //                                     0      1     2     3     4     5     6     7     8     9     
static const uint16_t masshv5522[] = {0x100, 0x80, 0x40, 0x10, 0x01, 0x02, 0x04, 0x08, 0x20, 0x200, 0x00};
#endif 

#ifdef IV_13
static const uint8_t _segCharMap[] PROGMEM = {
  0,
  0x04,
  0x44,
  0xC6,
  0x69,
  0x3A,
  0xED,
  0x40,
  0xC9,
  0x0F,
  0x9C,
  0xE0,
  0x03,
  0x80,
  0,
  0x24,
  0x7E,
  0x06,
  0xEC,
  0xAE,
  0x96,
  0xBA,
  0xFA,
  0x0E,
  0xFE,
  0xBE,
  0x09,
  0x0B,
  0xA1,
  0x21,
  0x23,
  0xAC,
  0xAF,
  0xDE,
  0xF2,
  0x78,
  0xE6,
  0xF8,
  0xD8,
  0x7A,
  0xD2,
  0x50,
  0x66,
  0xDA,
  0x70,
  0x4A,
  0x5E,
  0x7E,
  0xDC,
  0x9E,
  0x5C,
  0xBA,
  0xF0,
  0x76,
  0x36,
  0x34,
  0xD6,
  0xB6,
  0xAC,
  0xC9,
  0x60,
  0x0F,
  0x4C,
  0x01,
  0x04,
  0xC9,
  0x06,
  0x0F,
  0x20,
  0x9C,
};
#endif

#ifdef IV_20
#define IV20_PIN_UPPER_DIAG 3  // Пин 1 — верхняя центральная диагональная нить
#define IV20_PIN_DOT 1         // Пин 2 — десятичный знак, точка
#define IV20_PIN_MID 2         // Пин 3 — средний горизонтальный сегмент
#define IV20_PIN_LL_VERT 8     // Пин 4 — нижний левый вертикальный сегмент
#define IV20_PIN_LOWER_DIAG 10  // Пин 5 — нижняя центральная диагональная нить
#define IV20_PIN_TOP 6         // Пин 7 — верхний горизонтальный сегмент
#define IV20_PIN_UR_VERT 4     // Пин 8 — верхний правый вертикальный сегмент
#define IV20_PIN_UL_VERT 7     // Пин 9 — верхний левый вертикальный сегмент
#define IV20_PIN_LR_VERT 0     // Пин 10 — нижний правый вертикальный сегмент
#define IV20_PIN_BOTTOM 9     // Пин 11 — нижний горизонтальный сегмент
#define IV20_SEG_TOP (1UL << IV20_PIN_TOP)                  // Верхний горизонтальный сегмент
#define IV20_SEG_UL (1UL << IV20_PIN_UL_VERT)               // Верхний левый вертикальный сегмент
#define IV20_SEG_UR (1UL << IV20_PIN_UR_VERT)               // Верхний правый вертикальный сегмент
#define IV20_SEG_MID (1UL << IV20_PIN_MID)                  // Средний горизонтальный сегмент
#define IV20_SEG_LL (1UL << IV20_PIN_LL_VERT)               // Нижний левый вертикальный сегмент
#define IV20_SEG_LR (1UL << IV20_PIN_LR_VERT)               // Нижний правый вертикальный сегмент
#define IV20_SEG_BOTTOM (1UL << IV20_PIN_BOTTOM)            // Нижний горизонтальный сегмент
#define IV20_SEG_UPPER_DIAG (1UL << IV20_PIN_UPPER_DIAG)    // Верхняя центральная диагональная нить
#define IV20_SEG_LOWER_DIAG (1UL << IV20_PIN_LOWER_DIAG)    // Нижняя центральная диагональная нить
#define IV20_SEG_DOT (1UL << IV20_PIN_DOT)                  // Десятичный знак, точка
static const uint16_t iv20DigitMap[] = {
  IV20_SEG_TOP | IV20_SEG_UL | IV20_SEG_UR | IV20_SEG_LL | IV20_SEG_LR | IV20_SEG_BOTTOM,
  IV20_SEG_UR  | IV20_SEG_LR,
  IV20_SEG_TOP | IV20_SEG_UR | IV20_SEG_MID | IV20_SEG_LL | IV20_SEG_BOTTOM,
  IV20_SEG_TOP | IV20_SEG_UR | IV20_SEG_MID | IV20_SEG_LR | IV20_SEG_BOTTOM,
  IV20_SEG_UL | IV20_SEG_UR | IV20_SEG_MID | IV20_SEG_LR,
  IV20_SEG_TOP | IV20_SEG_UL | IV20_SEG_MID | IV20_SEG_LR | IV20_SEG_BOTTOM,
  IV20_SEG_TOP | IV20_SEG_UL | IV20_SEG_MID | IV20_SEG_LL | IV20_SEG_LR | IV20_SEG_BOTTOM,
  IV20_SEG_TOP | IV20_SEG_UR | IV20_SEG_LR,
  IV20_SEG_TOP | IV20_SEG_UL | IV20_SEG_UR | IV20_SEG_MID | IV20_SEG_LL | IV20_SEG_LR | IV20_SEG_BOTTOM,
  IV20_SEG_TOP | IV20_SEG_UL | IV20_SEG_UR | IV20_SEG_MID | IV20_SEG_LR | IV20_SEG_BOTTOM,
  0
};
#endif

int32_t bufer[40];

int32_t buferDot[12] = {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5};
int32_t DotMooveBufer[12] = {6, 5, 6, 5, 6, 5, 6, 5, 6, 5, 6, 5};

boolean flipIndics[6];

byte display = 0;
byte effects = 2;
byte off_effects = 0;
byte on_effects = 0;
int32_t dmoove = 0;
int32_t Counter = 6;
int rand_arr[] = {0,1,2,3,4,5};
boolean dmooveright = true;
boolean dmooveleft = false;
boolean flipInit = true;
boolean flip_switch = true;
boolean lamp_dot_hv31 = false;
boolean lamp_plus_hv32 = false;
boolean lamp_celsius_hv31 = false;
boolean lamp_percent_hv32 = false;
boolean timeon = true;
volatile uint32_t second_ticks = 0;
portMUX_TYPE secondTimerMux = portMUX_INITIALIZER_UNLOCKED;
// Время от NTP (networkTask, ядро 0) передаётся в loop1 через эти поля под secondTimerMux,
// чтобы часы/минуты/секунды менял только loop1 и не было гонки с calculateTime()
bool time_pending = false;
int pend_h, pend_m, pend_s, pend_day, pend_month, pend_year;

int pricebtc, priceeth;
int sensorDisplayValue = 0;
byte sensorDisplayDigits = 0;

enum DisplayModeState : byte {
  MODE_TIME = 0,
  MODE_TIME_OFF,
  MODE_SENSOR_ON,
  MODE_SENSOR_HOLD,
  MODE_SENSOR_OFF,
  MODE_TIME_ON
};

DisplayModeState displayState = MODE_TIME;
byte transitionFromDisplay = 0;
byte transitionToDisplay = 0;
uint32_t modeHoldStarted = 0;
byte activeTransitionEffect = 0;

//        LD               RD
// 0b000000100000, 0b000100000000,

const int PWM_CHANNEL = 0;    // ESP32 имеет 16 каналов, которые могут генерировать 16 независимых сигналов.
const int PWM_FREQ = 15000;//1480;    // Официальный пример ESP32 использует частоту 5000 Гц.
const int PWM_RESOLUTION = 8; // Мы будем использовать то же разрешение, что и Uno (8 бит, 0-255), но ESP32 может достигать 16 бит.

// Максимальное значение рабочего цикла, основанное на разрешении ШИМ (будет 255, если разрешение составляет 8 бит)
const int MAX_DUTY_CYCLE = (int)(pow(2, PWM_RESOLUTION) - 1);

uint8_t nixiePwmValue(uint8_t brightness)
{
#if defined(IV_13) || defined(IV_20)
  return MAX_DUTY_CYCLE - brightness;
#else
  return brightness;
#endif
}
#if defined(IV_13) || defined(IV_20)
const int LED_OUTPUT_PIN = G;
#else
const int LED_OUTPUT_PIN = BL;
#endif

const int BUZZER_CHANNEL = 2;
#if defined(IV_13) || defined(IV_20)
const int BUZZER_PIN = 17;
#elif defined(IN_18)
const int BUZZER_PIN = 4;
#else
const int BUZZER_PIN = 27;
#endif
const int BUZZER_FREQ = 5000;

static enum {IDLE, ACTIVE, COOLDOWN}
buzzer_state = IDLE;

uint16_t vemllux;

// Яркость индикаторов: уровни по освещённости с гистерезисом
byte bright_level = 0;            // текущий уровень (индекс в mydata.bright_*)
byte bright_target_pct = 100;     // целевая яркость, %
int bright_duty = -1;             // текущая яркость 0..255 (до инверсии для IV), -1 — ещё не задана
bool bright_preview = false;      // предпросмотр яркости при настройке в веб-интерфейсе
uint32_t bright_preview_start = 0;
byte bright_preview_pct = 0;

// Яркость подсветки WS2812: то же самое для mydata.led_*
byte led_level = 0;
byte led_target_pct = 100;
int led_bright = -1;              // текущая яркость 0..255, -1 — ещё не задана
bool led_preview = false;
uint32_t led_preview_start = 0;
byte led_preview_pct = 0;

// Время: синхронизировано ли с NTP (до первой удачной синхронизации на IV показываются прочерки)
volatile bool time_synced = false;
volatile bool ntp_request = false;
volatile bool narod_request = false; // опросить narodmon сейчас (кнопка, смена ключа/ID) — делает networkTask // запросить внеочередную синхронизацию (обрабатывает networkTask)
bool ntp_begun = false;
SemaphoreHandle_t ntpMutex = NULL;

// narodmon.ru: датчики прибора находятся автоматически, вид определяется по коду type / единице
enum { NK_OTHER, NK_TEMP, NK_HUM, NK_PRESS, NK_SIGNAL };
struct NarodSensor {
  uint32_t id;
  byte type;
  float value;
  char name[32];
  char unit[12];
};
NarodSensor narod_sensors[NAROD_MAX];
byte narod_count = 0;
char narod_status[64] = "";        // текст ошибки последнего запроса (пусто — OK)
char narod_dev_name[40] = "";
SemaphoreHandle_t srcMutex = NULL; // защищает narod_* (пишет networkTask, читают loop1 и веб)
volatile bool offtime_active = false;

static inline bool time_in_range(byte h, byte m, byte sh, byte sm, byte eh, byte em) {
  int now = h * 60 + m;
  int start = sh * 60 + sm;
  int end = eh * 60 + em;
  if (start <= end) return now >= start && now < end;
  else return now >= start || now < end;
}

unsigned long previousMillis;

String SensorsAutoShowSelect2;
#define AUTOSHOW_SRC_NONE 255
#define AUTOSHOW_SRC_OWM_TEMP 4
#define AUTOSHOW_SRC_OWM_PRESS 5
#define AUTOSHOW_SRC_OWM_HUM 6
#define AUTOSHOW_SRC_BTC 7
#define AUTOSHOW_SRC_ETH 8
#define AUTOSHOW_SRC_USD_RUB 9
#define AUTOSHOW_SRC_DATE 10
#define AUTOSHOW_SRC_NRD_BASE 20
byte autoshow_value_map[16];
String WiFI_List;
char buffer[7] = "";
#if defined(IV_13) || defined(IV_20)
byte dec_buffer[8];
timerMinim DotRandomTimer(60000);
bool seg_anim_active = false;
uint16_t seg_current[6];
uint16_t seg_target[6];
bool seg_inited = false;
#ifdef IV_20
uint16_t iv20_tube_buffer[6];
#endif
uint16_t getCharCode(char symb);
#endif
byte scan_list_idx;
#define SCAN_MAX 20
String scan_ssids[SCAN_MAX];   // настоящие имена найденных сетей; в списке на странице — очищенные от HTML и запятых
byte scan_count = 0;

int optemperature, oppressure, ophumidity;
bool owm_valid = false;               // погода хотя бы раз получена (0 °C — тоже значение)
volatile bool owm_request = false;    // запросить погоду в networkTask (кнопка в настройках)
byte dots_anim_cur = 0;               // текущая анимация точек IV (при «случайной» — меняется, настройку не трогает)
int usdRubRate;
bool ap_show_scroll = false;