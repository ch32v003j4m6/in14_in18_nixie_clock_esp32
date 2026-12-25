// Глобальные объекты и состояние: светодиоды, таймеры, индикаторы, режимы, яркость, сеть
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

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
timerMinim OwmUpdateTimer(300000);
timerMinim CoinUpdateTimer(600000);
timerMinim buzzerTimer(150);
timerMinim alarmTimer(100);

enum AlarmState : byte { ALARM_IDLE, ALARM_PLAYING, ALARM_DONE };
volatile AlarmState alarm_state = ALARM_IDLE;
volatile byte alarm_test_cmd = 0;   // проверка из веб-интерфейса: N — играть будильник N (1..ALARM_MAX), 0xFF — стоп (выполняет loop2)
byte alarm_active = 0;              // какой будильник играет
byte alarm_play_melody = 0, alarm_play_volume = 100, alarm_play_duration = 30;   // его настройки на время игры
byte alarm_trig_h = 255, alarm_trig_m = 255;   // минута срабатывания (чтобы не запустить повторно в ту же минуту)
volatile byte buzzer_test_cmd = 0;  // проверка сигнала зуммера: 1 — старт, 2 — стоп (выполняет loop2)
volatile bool buzzer_testing = false;
// тренировка катодов (cathode_clean.h): идёт сейчас, шаг перебора цифр, команда из веб-интерфейса
#if defined(IN_14) || defined(IN_18)
#define CATHODE_CLEAN 1
#endif
volatile bool clean_active = false;
uint32_t clean_step = 0;
volatile byte clean_cmd = 0;        // 1 — запустить сейчас, 2 — остановить (выполняет loop1)
uint32_t buzzer_test_start = 0;
uint16_t alarm_note_idx = 0;
volatile unsigned long alarm_start_ms = 0;
volatile unsigned long alarm_note_start_ms = 0;
volatile unsigned long loop2_heartbeat_ms = 0;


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
byte effects = 2;               // эффект цифр: 0 — обычный, 1 — перебор, 2 — кроссфейд, 3 — затухание, 4 — волна (IN)
// число эффектов цифр (effects); «Волна» — только у газоразрядных ламп (nixie_driver.h)
#if defined(IV_13) || defined(IV_20)
#define DIGIT_EFFECTS 4
#else
#define DIGIT_EFFECTS 5
#endif
uint32_t dispSpiHz = 100000;    // частота SPI индикаторов; на время эффекта «затухание» — выше (effects.h)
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
const int PWM_RESOLUTION = 12; // 12 бит (0..4095): плавная регулировка внизу шкалы; при 15 кГц ESP32 даёт до 12 бит

// Максимальное значение скважности (4095 при 12 битах)
const int MAX_DUTY_CYCLE = (1 << PWM_RESOLUTION) - 1;

// Яркость 0..MAX_DUTY_CYCLE -> значение ШИМ (у IV-13/IV-20 управление инверсное)
uint16_t nixiePwmValue(uint16_t brightness)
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
int bright_duty = -1;             // текущая яркость 0..4095 (до инверсии для IV), -1 — ещё не задана
bool bright_preview = false;      // предпросмотр яркости при настройке в веб-интерфейсе
uint32_t bright_preview_start = 0;
byte bright_preview_pct = 0;

// Яркость подсветки WS2812: то же самое для mydata.led_*
byte led_level = 0;
byte led_target_pct = 100;
int led_bright = -1;              // текущая яркость 0..65535 (lum16), -1 — ещё не задана
bool led_preview = false;
uint32_t led_preview_start = 0;
byte led_preview_pct = 0;

// Время: синхронизированы ли системные часы по SNTP (до этого на IV показываются прочерки,
// а часы идут от секундного таймера); часы/минуты/секунды выставляет только loop1
volatile bool time_synced = false;
volatile bool ntp_request = false;
volatile bool narod_request = false; // опросить narodmon сейчас (кнопка, смена ключа/ID) — делает networkTask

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
timerMinim DotRandomTimer(60000);   // «случайные точки»: смена анимации раз в минуту
#if defined(IV_13) || defined(IV_20)
byte dec_buffer[8];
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
byte scan_list_idx2;   // выбор из списка для резервной сети
#define SCAN_MAX 20
String scan_ssids[SCAN_MAX];   // настоящие имена найденных сетей; в списке на странице — очищенные от HTML и запятых
byte scan_count = 0;

int optemperature, oppressure, ophumidity;
bool owm_valid = false;               // погода хотя бы раз получена (0 °C — тоже значение)
volatile bool owm_request = false;    // запросить погоду в networkTask (кнопка в настройках)
byte dots_anim_cur = 0;               // текущая анимация точек IV и IN-14 (при «случайной» — меняется, настройку не трогает)
// число вариантов анимации точек (mydata.iv13_dots_anim): у IN-14 — две точки в каждой лампе, вариантов больше
// последний вариант — «случайная»: раз в минуту одна из первых трёх (бегущая, две точки / разделители, попеременно)
#ifdef IN_14
#define DOTS_ANIM_COUNT 5
#else
#define DOTS_ANIM_COUNT 4
#endif
#define DOTS_ANIM_RANDOM (DOTS_ANIM_COUNT - 1)
int usdRubRate;
bool ap_show_scroll = false;
