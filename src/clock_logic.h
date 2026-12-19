// Чистая логика без обращения к железу и глобальным переменным: интервалы времени, смена даты,
// день недели, уровни яркости, таблицы громкости. Проверяется тестами на компьютере:
//   pio test -e native        (test/test_logic)
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#ifndef ARDUINO
typedef uint8_t byte;
#endif

// ---------- время ----------

static inline bool time_in_range(byte h, byte m, byte sh, byte sm, byte eh, byte em) {
  int now = h * 60 + m;
  int start = sh * 60 + sm;
  int end = eh * 60 + em;
  if (start <= end) return now >= start && now < end;
  else return now >= start || now < end;
}

// Следующий день: d 1..31, m0 0..11 (январь — 0), y2 0..99 (2000–2099: каждый 4-й год високосный)
inline void dateAdvance(int& d, int& m0, int& y2)
{
  static const byte dim[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  byte days = dim[m0 % 12];
  if (m0 == 1 && y2 % 4 == 0) days = 29;
  if (++d > days) {
    d = 1;
    if (++m0 > 11) {
      m0 = 0;
      y2 = (y2 + 1) % 100;
    }
  }
}

// День недели: 0 — Пн … 6 — Вс (алгоритм Сакамото); d 1..31, m0 0..11, y2 0..99 (2000–2099)
inline byte weekdayMon0(int d, int m0, int y2)
{
  static const byte t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  int y = 2000 + y2, m = m0 + 1;
  if (m < 3) y--;
  int w = (y + y / 4 - y / 100 + y / 400 + t[(m - 1) % 12] + d) % 7;   // 0 — воскресенье
  return (w + 6) % 7;
}

// ---------- часовые пояса ----------
// Правила POSIX TZ для системного времени (SNTP), без перехода на летнее время.
// Индекс пояса: 0..TZ_NAMED-1 — пояса России (названия в lang.h, TZ_NAMES), дальше — UTC-12..UTC+12.
#define TZ_NAMED 11
#define TZ_COUNT (TZ_NAMED + 25)
static const char* const TZ_POSIX[TZ_NAMED] = {
  "EET-2",
  "MSK-3",
  "SAMT-4",
  "YEKT-5",
  "OMST-6",
  "KRAT-7",
  "IRKT-8",
  "YAKT-9",
  "VLAT-10",
  "MAGT-11",
  "PETT-12",
};

// Индекс пояса «UTC+g» (g = -12..12)
inline byte tzIndexForGmt(int g) { return TZ_NAMED + 12 + (g < -12 ? -12 : g > 12 ? 12 : g); }

// Строка TZ для setenv("TZ"): у POSIX знак смещения обратный (UTC+7 -> "UTC-7")
inline void tzPosix(byte idx, char* out, int n)
{
  if (idx < TZ_NAMED) { snprintf(out, n, "%s", TZ_POSIX[idx]); return; }
  if (idx >= TZ_COUNT) idx = tzIndexForGmt(0);
  int g = idx - TZ_NAMED - 12;
  snprintf(out, n, "UTC%+d", -g);
}

// ---------- анимация яркости ламп IN-14 / IN-18 ----------
// Яркость каждой лампы — доля общей (Q15: 32768 = 1,0, т. е. 100 % от яркости, заданной пользователем).
// У каждой лампы своё состояние (TubeAnim): текущая яркость, яркость в начале импульса, время запуска,
// фаза. Импульс: быстрое плавное разгорание от ТЕКУЩЕЙ яркости до пика (smoothstep), затем медленное
// затухание от пика до фона по (1 − t)^power. Повторный импульс во время затухания начинается с текущей
// яркости — без сброса. Режимы решают, когда запускать импульсы (nixie_driver.h).
//
// Параметры по умолчанию (меняются в веб-интерфейсе, вступают в силу сразу):
#define BANIM_BASE_BRIGHTNESS  25    // фон, % от общей яркости
#define BANIM_PEAK_BRIGHTNESS  100   // пик, % от общей яркости
#define BANIM_ATTACK_TIME_MS   35    // разгорание
#define BANIM_DECAY_TIME_MS    950   // затухание
#define BANIM_WAVE_STEP_MS     90    // задержка между соседними лампами в волне
#define BANIM_WAVE_PERIOD_MS   1000  // волна запускается каждую секунду
#define BANIM_DECAY_POWER_X10  20    // степень затухания · 10 (2,0)
#define BANIM_SYNC_DIGITS      1     // SYNC_DIGIT_CHANGE_WITH_WAVE: цифра лампы меняется, когда к ней приходит волна
#define BANIM_UPDATE_MS        5     // пересчёт яркости — каждый период программного ШИМ
// пределы настроек
#define BANIM_BASE_MAX 90
#define BANIM_ATTACK_MIN 5
#define BANIM_ATTACK_MAX 300
#define BANIM_DECAY_MIN 50
#define BANIM_DECAY_MAX 3000
#define BANIM_STEP_MIN 10
#define BANIM_STEP_MAX 300
#define BANIM_POWER_MIN_X10 10
#define BANIM_POWER_MAX_X10 40

// режимы
#define BANIM_WAVE_RTL        0   // волна 5 → 0 каждую секунду
#define BANIM_WAVE_LTR        1   // волна 0 → 5 каждую секунду
#define BANIM_WAVE_PING_PONG  2   // нечётная секунда 0 → 5, чётная 5 → 0
#define BANIM_CHANGED_DIGITS  3   // вспыхивают только лампы, где сменилась цифра
#define BANIM_RANDOM_FLASH    4   // лампы вспыхивают и гаснут до фона в случайные моменты, каждая сама по себе
#define BANIM_RANDOM_MODE     5   // случайный: раз в минуту (в начале минуты) — другой из режимов выше
#define BANIM_MODES           6

#define BANIM_RANDOM_SPREAD_MS 1500   // случайная часть паузы между вспышками одной лампы

#define BANIM_LUT 256             // таблица затухания (1 − t)^power, 257 точек, линейная интерполяция

struct BrightAnimParams {
  uint16_t baseQ15, peakQ15;
  uint32_t attackUs, decayUs, stepUs;
  byte lutPowerX10;               // для какой степени построена таблица (0 — не построена)
  uint16_t decayLut[BANIM_LUT + 1];
};

inline void brightAnimSetParams(BrightAnimParams& p, byte basePct, byte peakPct, uint16_t attackMs,
                                uint16_t decayMs, uint16_t stepMs, byte powerX10)
{
  if (basePct > BANIM_BASE_MAX) basePct = BANIM_BASE_MAX;
  if (peakPct > 100) peakPct = 100;
  if (peakPct < basePct) peakPct = basePct;
  if (powerX10 < BANIM_POWER_MIN_X10) powerX10 = BANIM_POWER_MIN_X10;
  if (powerX10 > BANIM_POWER_MAX_X10) powerX10 = BANIM_POWER_MAX_X10;
  p.baseQ15 = (uint16_t)((uint32_t)basePct * 32768 / 100);
  p.peakQ15 = (uint16_t)((uint32_t)peakPct * 32768 / 100);
  p.attackUs = (uint32_t)(attackMs ? attackMs : 1) * 1000;
  p.decayUs = (uint32_t)(decayMs ? decayMs : 1) * 1000;
  p.stepUs = (uint32_t)stepMs * 1000;
  if (p.lutPowerX10 != powerX10) {   // таблица — только при смене степени (powf не в прерывании)
    for (int k = 0; k <= BANIM_LUT; k++)
      p.decayLut[k] = (uint16_t)(powf(1.0f - (float)k / BANIM_LUT, powerX10 / 10.0f) * 32768.0f + 0.5f);
    p.lutPowerX10 = powerX10;
  }
}

// smoothstep t²·(3 − 2t), t и результат в Q15
inline uint32_t smoothstepQ15(uint32_t t)
{
  if (t >= 32768) return 32768;
  return (uint32_t)(((uint64_t)t * t * (3 * 32768 - 2 * t)) >> 30);
}

// (1 − t)^power по таблице, t в Q15
inline uint32_t decayCurveQ15(uint32_t t, const BrightAnimParams& p)
{
  if (t >= 32768) return 0;
  uint32_t i = t >> 7, f = t & 127;   // 32768 / 256 = 128
  return (p.decayLut[i] * (128 - f) + p.decayLut[i + 1] * f) >> 7;
}

enum { TUBE_IDLE = 0, TUBE_ATTACK, TUBE_DECAY };

struct TubeAnim {
  uint16_t cur;     // текущая яркость, Q15
  uint16_t start;   // яркость в начале импульса
  uint32_t t0;      // время запуска импульса, мкс
  byte state;
};

inline void tubeAnimReset(TubeAnim& a, const BrightAnimParams& p)
{
  a.cur = a.start = p.baseQ15;
  a.t0 = 0;
  a.state = TUBE_IDLE;
}

// Импульс: разгорание начинается с текущей яркости
inline void tubeAnimTrigger(TubeAnim& a, uint32_t atUs)
{
  a.start = a.cur;
  a.t0 = atUs;
  a.state = TUBE_ATTACK;
}

// Яркость лампы в момент nowUs (Q15)
inline uint16_t tubeAnimUpdate(TubeAnim& a, uint32_t nowUs, const BrightAnimParams& p)
{
  uint32_t el = nowUs - a.t0;
  if ((int32_t)el < 0) el = 0;   // импульс запланирован чуть позже кадра
  if (a.state == TUBE_ATTACK) {
    if (el < p.attackUs) {
      uint32_t t = (uint32_t)((uint64_t)el * 32768 / p.attackUs);
      int32_t d = (int32_t)p.peakQ15 - (int32_t)a.start;
      a.cur = (uint16_t)((int32_t)a.start + (int32_t)(((int64_t)d * smoothstepQ15(t)) >> 15));
      return a.cur;
    }
    a.state = TUBE_DECAY;
  }
  if (a.state == TUBE_DECAY) {
    uint32_t d = el - p.attackUs;
    if (d < p.decayUs) {
      uint32_t t = (uint32_t)((uint64_t)d * 32768 / p.decayUs);
      a.cur = (uint16_t)(p.baseQ15 + ((((uint32_t)p.peakQ15 - p.baseQ15) * decayCurveQ15(t, p)) >> 15));
      return a.cur;
    }
    a.state = TUBE_IDLE;
  }
  a.cur = p.baseQ15;   // после затухания — фон
  return a.cur;
}

// Случайные вспышки: через сколько после своей вспышки лампа вспыхнет снова. Не раньше, чем импульс
// почти затух (разгорание + 60 % затухания), плюс случайная часть до BANIM_RANDOM_SPREAD_MS. rnd — любое
// случайное число (esp_random)
inline uint32_t randomFlashGapUs(uint32_t rnd, const BrightAnimParams& p)
{
  return p.attackUs + p.decayUs * 3 / 5 + (rnd % (BANIM_RANDOM_SPREAD_MS * 1000UL));
}

// Порядковый номер лампы в волне (0 — первая): rtl — справа налево
inline byte waveIndex(byte tube, bool rtl) { return rtl ? 5 - tube : tube; }

// Направление волны в начале секунды sec: RTL / LTR, «туда-обратно» — нечётная 0 → 5, чётная 5 → 0
inline bool waveRtlFor(byte mode, int sec)
{
  if (mode == BANIM_WAVE_RTL) return true;
  if (mode == BANIM_WAVE_LTR) return false;
  return (sec & 1) == 0;
}

// ---------- уровни яркости ----------

// Сортировка уровней по порогу (у первого порог всегда 0); cur следует за своим уровнем
bool sortLevels(uint16_t* lux, byte* pct, byte n, byte& cur)
{
  bool changed = false;
  for (byte i = 1; i < n; i++) {
    for (byte j = i; j > 0 && lux[j] < lux[j - 1]; j--) {
      uint16_t l = lux[j]; lux[j] = lux[j - 1]; lux[j - 1] = l;
      byte p = pct[j]; pct[j] = pct[j - 1]; pct[j - 1] = p;
      if (cur == j) cur = j - 1;
      else if (cur == j - 1) cur = j;
      changed = true;
    }
  }
  if (lux[0] != 0) { lux[0] = 0; changed = true; }
  return changed;
}

// Выбор уровня по освещённости. Не зависит от порядка уровней в массиве.
// Гистерезис: остаёмся на текущем уровне cur, пока lux в его полосе, расширенной на hyst %.
byte selectLevel(int lux, const uint16_t* luxArr, byte n, byte cur, byte hyst)
{
  if (lux < 0) lux = 0;
  byte best = 0;
  for (byte i = 0; i < n; i++)
    if ((uint32_t)lux >= luxArr[i] && luxArr[i] >= luxArr[best]) best = i;
  if (cur >= n || cur == best) return best;
  uint32_t h = hyst;
  uint32_t lo = luxArr[cur];
  uint32_t hi = UINT32_MAX;
  for (byte i = 0; i < n; i++)
    if (luxArr[i] > lo && luxArr[i] < hi) hi = luxArr[i];
  uint32_t l100 = (uint32_t)lux * 100;
  bool above_lo = l100 >= lo * (100 - h);
  bool below_hi = (hi == UINT32_MAX) || l100 < hi * (100 + h);
  return (above_lo && below_hi) ? cur : best;
}

// Плавный переход: за шаг 1/4 оставшейся разницы (но не меньше 1)
int fadeTo(int cur, int target)
{
  if (cur < 0) return target;
  if (cur == target) return cur;
  int d = (target - cur) / 4;
  if (d == 0) d = (target > cur) ? 1 : -1;
  return cur + d;
}

// ---------- яркость индикаторов и подсветки WS2812 ----------
// Глаз воспринимает яркость нелинейно: при линейной шкале (% = доля мощности) от 50 до 100 % яркость
// почти не менялась, а вся разница была внизу. Теперь % — светлота по CIE 1931 (L* = 4 + 0,96·%, чтобы 1 %
// ещё светился), а на выход идёт яркость Y(L*) с точностью 1/65535: в WS2812 — общий множитель цвета,
// на индикаторы — скважность ШИМ 12 бит (lum16 >> 4).
static const uint16_t LUM16[101] = {
  0, 360, 429, 499, 569, 640, 718, 801, 890, 986, 1089, 1198,
  1315, 1439, 1570, 1709, 1856, 2012, 2175, 2348, 2529, 2719, 2919, 3128,
  3347, 3576, 3816, 4065, 4326, 4597, 4879, 5173, 5478, 5795, 6124, 6465,
  6819, 7185, 7565, 7957, 8363, 8782, 9215, 9662, 10123, 10599, 11089, 11594,
  12115, 12650, 13202, 13769, 14352, 14951, 15567, 16199, 16849, 17515, 18199, 18900,
  19619, 20357, 21112, 21886, 22678, 23490, 24320, 25170, 26040, 26929, 27839, 28768,
  29718, 30689, 31681, 32694, 33728, 34784, 35861, 36961, 38082, 39227, 40394, 41584,
  42797, 44033, 45293, 46577, 47885, 49217, 50574, 51955, 53361, 54793, 56249, 57732,
  59240, 60774, 62334, 63921, 65535
};

inline uint16_t lum16(byte pct)
{
  return LUM16[pct > 100 ? 100 : pct];
}

// Пересчёт яркости прежней линейной шкалы в новую так, чтобы светило так же (миграция v5)
static const byte LUM_OLD_TO_NEW[101] = {
  0, 5, 12, 17, 20, 24, 26, 29, 31, 33, 35, 37, 39, 40, 42, 43, 45, 46, 47, 49,
  50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 64, 65, 66, 67, 67,
  68, 69, 70, 70, 71, 72, 72, 73, 74, 74, 75, 76, 76, 77, 78, 78, 79, 79, 80, 81,
  81, 82, 82, 83, 83, 84, 84, 85, 85, 86, 86, 87, 87, 88, 88, 89, 89, 90, 90, 91,
  91, 92, 92, 93, 93, 94, 94, 95, 95, 95, 96, 96, 97, 97, 98, 98, 98, 99, 99, 100,
  100
};

inline byte lumOldToNew(byte pct)
{
  return LUM_OLD_TO_NEW[pct > 100 ? 100 : pct];
}

// ---------- громкость зуммера ----------

// Громкость пьезозуммера. Громкость звука задаёт амплитуда основной гармоники ШИМ, она равна sin(π·D)
// (D — скважность, максимум при 50 %), а слух воспринимает громкость логарифмически. Поэтому раньше
// (громкость → скважность напрямую) почти вся регулировка была внизу шкалы: от 30 % до 100 % звук почти
// не менялся. Теперь % громкости переводится в децибелы — 100 % = максимум, 1 % = −30 дБ, каждые 10 %
// примерно +3 дБ, — а амплитуда в скважность: D = asin(A) / π. ШИМ 12 бит, чтобы тихие уровни не были ступеньками.
#define BUZZER_RES_BITS 12
#define BUZZER_RANGE_DB 30.0f

// Скважность (из 4096) для громкости 0..100 % — посчитана заранее по формуле выше: без powf/asinf
// в прошивке меньше на ~5 КБ
static const uint16_t BUZZER_DUTY_TABLE[101] = {
  0, 41, 43, 44, 46, 47, 49, 51, 53, 55, 56, 58, 61, 63, 65, 67, 70,
  72, 75, 77, 80, 83, 86, 89, 92, 95, 99, 102, 106, 110, 114, 118, 122, 126,
  131, 135, 140, 145, 150, 156, 161, 167, 173, 179, 185, 192, 199, 206, 213, 221, 229,
  237, 246, 255, 264, 273, 283, 293, 304, 315, 326, 338, 351, 363, 377, 390, 405, 419,
  435, 451, 468, 485, 503, 522, 542, 562, 584, 606, 629, 654, 679, 706, 734, 763, 794,
  827, 861, 898, 936, 977, 1021, 1068, 1119, 1173, 1234, 1300, 1375, 1462, 1567, 1706, 2048
};

uint16_t buzzerDuty(byte vol) {
  return BUZZER_DUTY_TABLE[vol > 100 ? 100 : vol];
}

// Пересчёт громкости прежней шкалы (скважность = % / 2) в новую так, чтобы звучало так же (миграция v4)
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
