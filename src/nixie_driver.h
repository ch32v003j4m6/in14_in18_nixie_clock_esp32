// Вывод на газоразрядные индикаторы IN-14 / IN-18 и программный ШИМ отдельных ламп (эффект «Волна»)
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.
//
// Лампы подключены статически: каждый катод — свой выход регистров HV5222/HV5522, общую яркость задаёт
// аппаратный ШИМ на выводе гашения (BL). Отдельной яркости ламп в схеме нет, поэтому для «Волны» регистры
// переписываются программно: каждый период NPWM_PERIOD_US все лампы загораются, а затем каждая гаснет в
// свой момент (до 7 записей за период). Моменты отсчитывает аппаратный таймер 0, записи делает задача
// npwmTask с высоким приоритетом — без delay() и блокирующих циклов в основном цикле.
// Общая яркость, ночной режим и регулировка остаются на аппаратном ШИМ и умножаются на яркость ламп.

#if !(defined(IV_13) || defined(IV_20))
#define NIXIE_PWM 1
#define NPWM_PERIOD_US 5000        // период программного ШИМ: 200 Гц (= WAVE_UPDATE_MS)
#define NPWM_SPI_HZ 1000000        // запись в регистры ~0,1 мс (при 100 кГц — ~1 мс)
#define NPWM_MERGE_US 60           // гашение ближе этого к текущей записи делается в ней же
#define WAVE_RAMP_MS 250           // плавный вход в эффект и выход из него (без скачка 100 % <-> 25 %)

#ifdef IN_14
#define NIXIE_WORDS 3
#else
#define NIXIE_WORDS 2
#endif

hw_timer_t* npwmTimer = NULL;
TaskHandle_t npwmTaskHandle = NULL;
portMUX_TYPE npwmMux = portMUX_INITIALIZER_UNLOCKED;
uint32_t npwmTube[6][NIXIE_WORDS];   // вклад каждой лампы (цифра и её точки) в слова регистров
uint32_t npwmExtra[NIXIE_WORDS];     // символьные лампы °C, %, +, −
volatile bool waveWanted = false;    // loop1: эффект должен работать сейчас
volatile bool npwmActive = false;    // вывод ведёт npwmTask, UpdateDisplay только готовит кадр
volatile uint32_t waveSecUs = 0;     // micros() начала текущей секунды (loop1)
volatile bool waveRtl = false;       // волна этой секунды идёт справа налево
volatile bool waveRtlPrev = false;   // направление прошлой (её шлейф может ещё догорать)

// Слова регистров: w[0] — HV5222 №1, w[1] — №2, w[2] — №3 (IN-14)
void nixieWrite(const uint32_t* w, uint32_t hz)
{
  hspi->beginTransaction(SPISettings(hz, MSBFIRST, SPI_MODE2));
  CS_OFF_HSPI;
#ifdef IN_14
  hspi->transfer32(w[2]);
  hspi->transfer32(w[1]);
  hspi->transfer32(w[0]);
#else
  hspi->transfer32(w[1]);
  hspi->transfer32(w[0]);
#endif
  hspi->endTransaction();
  CS_ON_HSPI;
}

// Вклад лампы i с катодами b (маска masshv5522 и точки) в слова регистров
void nixieTubeWords(byte i, uint32_t b, uint32_t* w)
{
  for (byte k = 0; k < NIXIE_WORDS; k++) w[k] = 0;
#ifdef IN_14
  switch (i) {
    case 0: w[0] = b << 20; break;
    case 1: w[0] = b << 8; break;
    case 2: w[1] = b << 26; w[0] = b >> 6; break;
    case 3: w[1] = b << 14; break;
    case 4: w[1] = b; break;
    case 5: w[2] = b << 20; break;
  }
#else
  switch (i) {
    case 0: w[0] = b << 20; break;
    case 1: w[0] = b << 10; break;
    case 2: w[0] = b; break;
    case 3: w[1] = b << 20; break;
    case 4: w[1] = b << 10; break;
    case 5: w[1] = b; break;
  }
#endif
}

void IRAM_ATTR npwmIsr()
{
  BaseType_t woken = pdFALSE;
  if (npwmTaskHandle) vTaskNotifyGiveFromISR(npwmTaskHandle, &woken);
  if (woken) portYIELD_FROM_ISR();
}

static void npwmArm(int32_t us)
{
  if (us < 15) us = 15;
  timerWrite(npwmTimer, 0);
  timerAlarmWrite(npwmTimer, us, false);
  timerAlarmEnable(npwmTimer);
}

void npwmTask(void* pv)
{
  uint32_t frameStart = 0;
  uint32_t onUs[6] = {0};
  uint32_t tw[6][NIXIE_WORDS], ex[NIXIE_WORDS], last[NIXIE_WORDS];
  bool haveLast = false;
  int32_t k = 0;   // доля эффекта, Q15: 0 — все лампы 100 %, 32768 — волна полностью
  const int32_t kStep = 32768L * NPWM_PERIOD_US / (WAVE_RAMP_MS * 1000L);
  for (;;) {
    if (!npwmActive) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      if (!npwmActive) continue;
      frameStart = micros() - NPWM_PERIOD_US;   // сразу новый кадр
      haveLast = false;
      k = 0;
    } else {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));   // таймаут — страховка, если прерывание потерялось
    }
    uint32_t now = micros();
    if (now - frameStart >= NPWM_PERIOD_US) {
      // новый кадр: снимок цифр и расчёт яркости ламп
      frameStart += NPWM_PERIOD_US;
      if (now - frameStart >= NPWM_PERIOD_US) frameStart = now;
      portENTER_CRITICAL(&npwmMux);
      memcpy(tw, npwmTube, sizeof(tw));
      memcpy(ex, npwmExtra, sizeof(ex));
      uint32_t sec = waveSecUs;
      bool rtl = waveRtl, prevRtl = waveRtlPrev;
      portEXIT_CRITICAL(&npwmMux);
      // параметры из настроек — каждый кадр, изменения в веб-интерфейсе видны сразу
      WaveParams wp = waveParams(mydata.wave_min, mydata.wave_attack, mydata.wave_decay, mydata.wave_step);
      k = waveWanted ? min<int32_t>(k + kStep, 32768) : max<int32_t>(k - kStep, 0);
      if (k == 0 && !waveWanted) {
        // эффект закончился: все лампы на 100 %, дальше выводит UpdateDisplay
        uint32_t w[NIXIE_WORDS];
        for (byte j = 0; j < NIXIE_WORDS; j++) { w[j] = ex[j]; for (byte i = 0; i < 6; i++) w[j] |= tw[i][j]; }
        nixieWrite(w, NPWM_SPI_HZ);
        npwmActive = false;
        continue;
      }
      int32_t el = (int32_t)(now - sec);
      if (el < 0 || el > WAVE_INTERVAL_MS * 1000L * 2) el = WAVE_INTERVAL_MS * 1000L;   // секунда не началась — без импульса
      for (byte i = 0; i < 6; i++) {
        uint32_t lvl = waveTubeLevelQ15(i, el, rtl, prevRtl, wp);
        lvl = 32768 - (((32768 - lvl) * (uint32_t)k) >> 15);
        onUs[i] = (lvl * NPWM_PERIOD_US) >> 15;
      }
    }
    // какие лампы горят в этот момент кадра
    uint32_t t = micros() - frameStart;
    uint32_t w[NIXIE_WORDS];
    for (byte j = 0; j < NIXIE_WORDS; j++) w[j] = ex[j];
    uint32_t next = NPWM_PERIOD_US;
    for (byte i = 0; i < 6; i++) {
      if (onUs[i] >= NPWM_PERIOD_US || onUs[i] > t + NPWM_MERGE_US) {
        for (byte j = 0; j < NIXIE_WORDS; j++) w[j] |= tw[i][j];
        if (onUs[i] < next) next = onUs[i];
      }
    }
    if (!haveLast || memcmp(w, last, sizeof(w))) {
      nixieWrite(w, NPWM_SPI_HZ);
      memcpy(last, w, sizeof(w));
      haveLast = true;
    }
    npwmArm((int32_t)(frameStart + next - micros()));
  }
}

void npwmInit()
{
  npwmTimer = timerBegin(0, 80, true);   // 1 мкс
  timerAttachInterrupt(npwmTimer, &npwmIsr, true);
  xTaskCreatePinnedToCore(npwmTask, "npwm", 3072, NULL, 5, &npwmTaskHandle, 1);
}
#endif
