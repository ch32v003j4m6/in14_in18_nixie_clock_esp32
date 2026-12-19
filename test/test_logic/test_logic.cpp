// Тесты чистой логики часов (src/clock_logic.h) на компьютере: pio test -e native
#include <unity.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "clock_logic.h"

void setUp() {}
void tearDown() {}

static void checkNext(int d, int m0, int y2, int ed, int em0, int ey2) {
  dateAdvance(d, m0, y2);
  TEST_ASSERT_EQUAL_INT(ed, d);
  TEST_ASSERT_EQUAL_INT(em0, m0);
  TEST_ASSERT_EQUAL_INT(ey2, y2);
}

void test_date_advance() {
  checkNext(19, 11, 26, 20, 11, 26);   // обычный день
  checkNext(30, 3, 26, 1, 4, 26);      // 30 апреля -> 1 мая
  checkNext(31, 11, 26, 1, 0, 27);     // Новый год
  checkNext(28, 1, 27, 1, 2, 27);      // 2027 не високосный
  checkNext(28, 1, 28, 29, 1, 28);     // 2028 високосный
  checkNext(29, 1, 28, 1, 2, 28);
  checkNext(31, 11, 99, 1, 0, 0);      // 2099 -> 2000
}

void test_weekday() {
  // 0 — Пн … 6 — Вс; даты сверены с date(1)
  TEST_ASSERT_EQUAL_UINT8(5, weekdayMon0(19, 11, 26));   // 19.12.2026 — суббота
  TEST_ASSERT_EQUAL_UINT8(3, weekdayMon0(1, 0, 26));     // 01.01.2026 — четверг
  TEST_ASSERT_EQUAL_UINT8(1, weekdayMon0(29, 1, 28));    // 29.02.2028 — вторник
  TEST_ASSERT_EQUAL_UINT8(5, weekdayMon0(1, 0, 0));      // 01.01.2000 — суббота
  TEST_ASSERT_EQUAL_UINT8(3, weekdayMon0(31, 11, 99));   // 31.12.2099 — четверг
  TEST_ASSERT_EQUAL_UINT8(3, weekdayMon0(14, 2, 24));    // 14.03.2024 — четверг
  // семь дней подряд — все дни недели по кругу
  int d = 1, m = 5, y = 26;
  byte w = weekdayMon0(d, m, y);
  for (int i = 0; i < 400; i++) {
    dateAdvance(d, m, y);
    byte n = weekdayMon0(d, m, y);
    TEST_ASSERT_EQUAL_UINT8((w + 1) % 7, n);
    w = n;
  }
}

void test_time_in_range() {
  TEST_ASSERT_TRUE(time_in_range(10, 0, 9, 0, 18, 0));
  TEST_ASSERT_FALSE(time_in_range(18, 0, 9, 0, 18, 0));    // конец не входит
  TEST_ASSERT_TRUE(time_in_range(9, 0, 9, 0, 18, 0));      // начало входит
  TEST_ASSERT_TRUE(time_in_range(23, 30, 22, 0, 7, 0));    // через полночь
  TEST_ASSERT_TRUE(time_in_range(3, 0, 22, 0, 7, 0));
  TEST_ASSERT_FALSE(time_in_range(12, 0, 22, 0, 7, 0));
}

void test_levels() {
  const uint16_t lux[4] = {0, 15, 50, 100};
  TEST_ASSERT_EQUAL_UINT8(2, selectLevel(60, lux, 4, 255, 10));   // без текущего — по порогу
  TEST_ASSERT_EQUAL_UINT8(0, selectLevel(-5, lux, 4, 255, 10));
  TEST_ASSERT_EQUAL_UINT8(3, selectLevel(5000, lux, 4, 255, 10));
  // гистерезис 10 %: вверх с уровня 1 только с 55 лк, вниз с уровня 2 только ниже 45 лк
  TEST_ASSERT_EQUAL_UINT8(1, selectLevel(52, lux, 4, 1, 10));
  TEST_ASSERT_EQUAL_UINT8(2, selectLevel(56, lux, 4, 1, 10));
  TEST_ASSERT_EQUAL_UINT8(2, selectLevel(46, lux, 4, 2, 10));
  TEST_ASSERT_EQUAL_UINT8(1, selectLevel(44, lux, 4, 2, 10));
  // порядок уровней в массиве не важен
  const uint16_t shuffled[4] = {50, 0, 100, 15};
  TEST_ASSERT_EQUAL_UINT8(0, selectLevel(60, shuffled, 4, 255, 0));

  uint16_t l[4] = {100, 0, 50, 15};
  byte p[4] = {90, 10, 60, 30};
  byte cur = 0;   // уровень с порогом 100
  TEST_ASSERT_TRUE(sortLevels(l, p, 4, cur));
  const uint16_t el[4] = {0, 15, 50, 100};
  const byte ep[4] = {10, 30, 60, 90};
  TEST_ASSERT_EQUAL_UINT16_ARRAY(el, l, 4);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(ep, p, 4);
  TEST_ASSERT_EQUAL_UINT8(3, cur);
  TEST_ASSERT_FALSE(sortLevels(l, p, 4, cur));   // уже отсортировано

  TEST_ASSERT_EQUAL_INT(200, fadeTo(-1, 200));
  TEST_ASSERT_EQUAL_INT(150, fadeTo(100, 300));
  TEST_ASSERT_EQUAL_INT(101, fadeTo(100, 102));
  TEST_ASSERT_EQUAL_INT(99, fadeTo(100, 98));
}

void test_led_lum() {
  TEST_ASSERT_EQUAL_UINT16(0, lum16(0));
  TEST_ASSERT_EQUAL_UINT16(65535, lum16(100));
  TEST_ASSERT_EQUAL_UINT16(65535, lum16(150));
  TEST_ASSERT_TRUE(lum16(1) > 0);
  for (int p = 1; p <= 100; p++) {
    TEST_ASSERT_TRUE(lum16(p) > lum16(p - 1));
    // таблица = формула CIE: L* = 4 + 0.96·p
    double L = 4 + 0.96 * p;
    double Y = L > 8 ? pow((L + 16) / 116, 3) : L / 903.3;
    TEST_ASSERT_INT_WITHIN(1, (int)(Y * 65535 + 0.5), lum16(p));
  }
  TEST_ASSERT_INT_WITHIN(700, 13107, lum16(50));   // середина шкалы ~ 20 % мощности
  // пересчёт: прежние % (доля мощности) -> новые светят так же (с точностью шага шкалы)
  TEST_ASSERT_EQUAL_UINT8(0, lumOldToNew(0));
  TEST_ASSERT_EQUAL_UINT8(100, lumOldToNew(100));
  for (int v = 1; v <= 100; v++) {
    TEST_ASSERT_TRUE(lumOldToNew(v) >= lumOldToNew(v - 1));
    double want = v / 100.0 * 65535;
    byte n = lumOldToNew(v);
    double lo = n > 1 ? lum16(n - 1) : 0, hi = n < 100 ? lum16(n + 1) : 65535;
    TEST_ASSERT_TRUE(want >= lo && want <= hi);
  }
}

// смещение местного времени от UTC в минутах для пояса idx (через TZ, как на часах)
static int tzOffsetMin(byte idx, time_t at) {
  char tz[48];
  tzPosix(idx, tz, sizeof(tz));
  setenv("TZ", tz, 1);
  tzset();
  struct tm l;
  localtime_r(&at, &l);
  struct tm u;
  gmtime_r(&at, &u);
  int d = (l.tm_hour - u.tm_hour) * 60 + (l.tm_min - u.tm_min);
  int dd = l.tm_mday - u.tm_mday;
  if (dd > 1) dd = -1;      // через границу месяца
  if (dd < -1) dd = 1;
  return d + dd * 24 * 60;
}

void test_timezones() {
  const time_t winter = 1767225600;   // 01.01.2026 00:00 UTC
  const time_t summer = 1782864000;   // 01.07.2026 00:00 UTC
  const int expect[TZ_NAMED] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  for (int i = 0; i < TZ_NAMED; i++) {
    TEST_ASSERT_EQUAL_INT(expect[i] * 60, tzOffsetMin(i, winter));
    TEST_ASSERT_EQUAL_INT(expect[i] * 60, tzOffsetMin(i, summer));   // летнего времени нет
  }
  for (int g = -12; g <= 12; g++) {
    byte idx = tzIndexForGmt(g);
    TEST_ASSERT_EQUAL_INT(g * 60, tzOffsetMin(idx, winter));
    TEST_ASSERT_EQUAL_INT(g * 60, tzOffsetMin(idx, summer));
  }
  TEST_ASSERT_EQUAL_UINT8(TZ_COUNT - 1, tzIndexForGmt(12));
  TEST_ASSERT_EQUAL_UINT8(tzIndexForGmt(12), tzIndexForGmt(99));
  char s[48];
  tzPosix(tzIndexForGmt(7), s, sizeof(s));
  TEST_ASSERT_EQUAL_STRING("UTC-7", s);
  tzPosix(250, s, sizeof(s));          // мусор -> UTC+0
  TEST_ASSERT_EQUAL_STRING("UTC+0", s);
}

void test_wave() {
  const WaveParams p = waveParams(WAVE_MIN_BRIGHTNESS, WAVE_ATTACK_MS, WAVE_DECAY_MS, WAVE_STEP_MS);
  const uint16_t MINQ = 8192;   // 25 %
  TEST_ASSERT_EQUAL_UINT16(MINQ, p.minQ15);
  // интенсивность: 0 до прихода, плавно до 1 за ATTACK, плавно до 0 за DECAY
  TEST_ASSERT_EQUAL_UINT16(0, waveIntensityQ15(-1, p));
  TEST_ASSERT_EQUAL_UINT16(0, waveIntensityQ15(0, p));
  TEST_ASSERT_EQUAL_UINT16(32768, waveIntensityQ15(WAVE_ATTACK_MS * 1000, p));
  TEST_ASSERT_EQUAL_UINT16(0, waveIntensityQ15((WAVE_ATTACK_MS + WAVE_DECAY_MS) * 1000, p));
  uint16_t prev = 0;
  int maxJump = 0;
  for (int32_t t = 0; t <= (WAVE_ATTACK_MS + WAVE_DECAY_MS) * 1000 + 5000; t += 100) {
    uint16_t v = waveIntensityQ15(t, p);
    if (t <= WAVE_ATTACK_MS * 1000) TEST_ASSERT_TRUE(v >= prev);   // разгорание
    else TEST_ASSERT_TRUE(v <= prev);                              // затухание
    int j = abs((int)v - (int)prev);
    if (j > maxJump) maxJump = j;
    prev = v;
  }
  TEST_ASSERT_TRUE(maxJump < 32768 / 90);   // за 0,1 мс — меньше 1/90: без ступенек
  // формулы: середина разгорания 1 − 0,5³ = 0,875, середина затухания 0,5² = 0,25
  TEST_ASSERT_INT_WITHIN(40, 28672, waveIntensityQ15(WAVE_ATTACK_MS * 500, p));
  TEST_ASSERT_INT_WITHIN(40, 8192, waveIntensityQ15(WAVE_ATTACK_MS * 1000 + WAVE_DECAY_MS * 500, p));

  for (int dir = 0; dir < 2; dir++) {
    for (int32_t t = 0; t < WAVE_INTERVAL_MS * 1000; t += WAVE_UPDATE_MS * 1000)
      for (int i = 0; i < 6; i++) {
        uint16_t l = waveTubeLevelQ15(i, t, dir, !dir, p);
        TEST_ASSERT_TRUE(l >= MINQ && l <= 32768);   // не гаснет полностью
      }
    for (int i = 0; i < 6; i++)   // к концу секунды шлейф погас
      TEST_ASSERT_EQUAL_UINT16(MINQ, waveTubeLevelQ15(i, WAVE_INTERVAL_MS * 1000 - 1, dir, !dir, p));
  }
  int32_t peak = WAVE_ATTACK_MS * 1000;
  TEST_ASSERT_EQUAL_UINT16(32768, waveTubeLevelQ15(0, peak, false, true, p));
  TEST_ASSERT_EQUAL_UINT16(MINQ, waveTubeLevelQ15(5, peak, false, true, p));
  TEST_ASSERT_EQUAL_UINT16(32768, waveTubeLevelQ15(5, peak, true, false, p));
  int32_t p2 = 2 * WAVE_STEP_MS * 1000 + peak;   // шлейф за головой
  uint16_t l0 = waveTubeLevelQ15(0, p2, false, true, p), l1 = waveTubeLevelQ15(1, p2, false, true, p);
  TEST_ASSERT_TRUE(l1 > l0 && l0 > MINQ);

  // длинное затухание: шлейф переходит в следующую секунду без скачка
  const WaveParams lp = waveParams(10, 50, 2000, 100);
  for (int i = 0; i < 6; i++) {
    uint16_t end = waveTubeLevelQ15(i, WAVE_INTERVAL_MS * 1000 - 1, false, true, lp);
    uint16_t start = waveTubeLevelQ15(i, 0, true, false, lp);
    TEST_ASSERT_INT_WITHIN(100, end, start);
  }
  // пределы
  TEST_ASSERT_EQUAL_UINT16(29491, waveParams(200, 30, 600, 60).minQ15);   // не выше 90 %
  TEST_ASSERT_EQUAL_UINT16(0, waveParams(0, 30, 600, 60).minQ15);
}

void test_volume() {
  TEST_ASSERT_EQUAL_UINT16(0, buzzerDuty(0));
  TEST_ASSERT_EQUAL_UINT16(2048, buzzerDuty(100));   // 50 % скважности — максимум
  TEST_ASSERT_EQUAL_UINT16(2048, buzzerDuty(200));
  for (int v = 1; v <= 100; v++) {
    TEST_ASSERT_TRUE(buzzerDuty(v) >= buzzerDuty(v - 1));
    // таблица = формула: амплитуда −30 дБ … 0 дБ, скважность asin(A)/π
    double a = pow(10.0, -(100 - v) * 30.0 / (99.0 * 20.0));
    double d = asin(a) / M_PI * 4096.0;
    TEST_ASSERT_INT_WITHIN(1, (int)(d + 0.5), buzzerDuty(v));
  }
  TEST_ASSERT_EQUAL_UINT8(0, volumeOldToNew(0));
  TEST_ASSERT_EQUAL_UINT8(100, volumeOldToNew(100));
  TEST_ASSERT_EQUAL_UINT8(47, volumeOldToNew(10));
  for (int v = 1; v <= 100; v++) TEST_ASSERT_TRUE(volumeOldToNew(v) >= volumeOldToNew(v - 1));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_date_advance);
  RUN_TEST(test_weekday);
  RUN_TEST(test_time_in_range);
  RUN_TEST(test_levels);
  RUN_TEST(test_led_lum);
  RUN_TEST(test_timezones);
  RUN_TEST(test_wave);
  RUN_TEST(test_volume);
  return UNITY_END();
}
