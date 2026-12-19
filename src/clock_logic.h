// Чистая логика без обращения к железу и глобальным переменным: интервалы времени, смена даты,
// день недели, уровни яркости, таблицы громкости. Проверяется тестами на компьютере:
//   pio test -e native        (test/test_logic)
#pragma once
#include <stdint.h>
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

// Яркость в % -> 0..255 (инверсию для IV делает nixiePwmValue)
uint8_t pctToBright(byte pct)
{
  if (pct > 100) pct = 100;
  return (pct * 255 + 50) / 100;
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
