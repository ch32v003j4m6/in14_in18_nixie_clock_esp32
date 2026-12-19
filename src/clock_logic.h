// Чистая логика без обращения к железу и глобальным переменным: интервалы времени, смена даты,
// день недели, уровни яркости, таблицы громкости. Проверяется тестами на компьютере:
//   pio test -e native        (test/test_logic)
#pragma once
#include <stdint.h>
#include <stdio.h>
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

// ---------- эффект «Волна» (IN-14 / IN-18) ----------
// Импульс яркости пробегает по лампам: на чётной секунде слева направо, на нечётной — справа налево
// (или всегда в одну сторону). Лампа быстро разгорается (attack) и медленно гаснет (decay); следующая
// стартует через step, поэтому за головой волны тянется затухающий шлейф.
// Яркость лампы = общая · (min + (1 − min) · интенсивность). Параметры настраиваются в веб-интерфейсе,
// ниже — значения по умолчанию и допустимые пределы.
#define WAVE_MIN_BRIGHTNESS 25    // яркость фона, % от общей (0..90)
#define WAVE_ATTACK_MS   30       // разгорание (5..300)
#define WAVE_DECAY_MS    600      // затухание (50..2000)
#define WAVE_STEP_MS     60       // задержка между соседними лампами (10..300)
#define WAVE_INTERVAL_MS 1000     // волна запускается в начале каждой секунды
#define WAVE_UPDATE_MS   5        // пересчёт яркости — каждый период программного ШИМ
#define WAVE_MIN_LIMIT 90
#define WAVE_ATTACK_LIM_LO 5
#define WAVE_ATTACK_LIM_HI 300
#define WAVE_DECAY_LIM_LO 50
#define WAVE_DECAY_LIM_HI 2000
#define WAVE_STEP_LIM_LO 10
#define WAVE_STEP_LIM_HI 300

struct WaveParams {
  uint16_t minQ15;     // яркость фона, Q15 (32768 = 1,0)
  int32_t attackUs, decayUs, stepUs;
};

inline WaveParams waveParams(byte minPct, uint16_t attackMs, uint16_t decayMs, uint16_t stepMs)
{
  WaveParams p;
  if (minPct > WAVE_MIN_LIMIT) minPct = WAVE_MIN_LIMIT;
  p.minQ15 = (uint16_t)((uint32_t)minPct * 32768 / 100);
  p.attackUs = (int32_t)(attackMs < 1 ? 1 : attackMs) * 1000;
  p.decayUs = (int32_t)(decayMs < 1 ? 1 : decayMs) * 1000;
  p.stepUs = (int32_t)stepMs * 1000;
  return p;
}

// Интенсивность импульса (Q15) через localUs микросекунд после его прихода на лампу:
// разгорание 1 − (1 − x)³, затухание (1 − x)², до прихода и после затухания — 0
inline uint16_t waveIntensityQ15(int32_t localUs, const WaveParams& p)
{
  if (localUs < 0) return 0;
  if (localUs < p.attackUs) {
    uint32_t y = 32768 - (uint32_t)((uint64_t)localUs * 32768 / p.attackUs);   // 1 − x
    uint32_t y3 = (uint32_t)(((uint64_t)y * y * y) >> 30);
    return 32768 - y3;
  }
  localUs -= p.attackUs;
  if (localUs < p.decayUs) {
    uint32_t y = 32768 - (uint32_t)((uint64_t)localUs * 32768 / p.decayUs);
    return (uint16_t)(((uint32_t)y * y) >> 15);
  }
  return 0;
}

static inline uint16_t waveImpulse(byte tube, int32_t elapsedUs, bool rightToLeft, const WaveParams& p)
{
  byte index = rightToLeft ? 5 - tube : tube;
  return waveIntensityQ15(elapsedUs - (int32_t)index * p.stepUs, p);
}

// Яркость лампы tube (0..5) относительно общей (Q15, от min до 1) через elapsedUs после начала секунды.
// Если шлейф прошлой волны (направление prevRtl) ещё не погас — берётся большее, чтобы не было скачка.
inline uint16_t waveTubeLevelQ15(byte tube, int32_t elapsedUs, bool rtl, bool prevRtl, const WaveParams& p)
{
  uint32_t in = waveImpulse(tube, elapsedUs, rtl, p);
  uint32_t prev = waveImpulse(tube, elapsedUs + WAVE_INTERVAL_MS * 1000L, prevRtl, p);
  if (prev > in) in = prev;
  return p.minQ15 + (((uint32_t)(32768 - p.minQ15) * in) >> 15);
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
