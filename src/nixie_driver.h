// Вывод на газоразрядные индикаторы IN-14 / IN-18 и анимация яркости отдельных ламп
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.
//
// Схема: лампы подключены статически (без мультиплексирования) — каждый катод на своём выходе регистров
// HV5222/HV5522, общую яркость задаёт аппаратный ШИМ на выводе гашения BL (регулировка, автояркость,
// ночной режим). Отдельной яркости ламп в схеме нет, поэтому она сделана программным ШИМ: каждый период
// NPWM_PERIOD_US (5 мс, 200 Гц — частота постоянная) все лампы загораются, а затем каждая гаснет в свой
// момент (до 7 записей в регистры за период). Моменты отсчитывает аппаратный таймер 0, записи делает
// задача npwmTask с высоким приоритетом; основной цикл не ждёт, delay() и циклов ожидания нет.
// Яркость ламп — доля общей, т. е. аппаратный ШИМ и ограничения схемы не меняются.
//
// Анимация (кривые и параметры — clock_logic.h, BANIM_*): у каждой лампы своё состояние TubeAnim;
// режимы решают, когда запускать импульсы:
//   волна (справа налево / слева направо / туда-обратно) — в начале секунды лампе i назначается импульс
//     через waveIndex · шаг; хвост предыдущей волны не сбрасывается, новый импульс разгорается с текущей яркости;
//   вспышка изменившихся цифр — импульс сразу у ламп, где сменилась цифра;
//   случайные вспышки — у каждой лампы следующий импульс в случайный момент (randomFlashGapUs);
//   случайный — раз в минуту другой из режимов выше (состояние ламп сохраняется, смена плавная).
// Другой эффект цифр — без анимации (программный ШИМ выключен).
// Синхронизация цифр (anim_sync): цифра лампы берётся из буфера актуального времени (npwmDigit) в момент
// прихода к ней волны и держится в буфере отображения (shownDigit); точки и символы — без задержки.

#if !(defined(IV_13) || defined(IV_20))
#define NIXIE_PWM 1
#define NPWM_PERIOD_US 5000        // период программного ШИМ: 200 Гц (= BANIM_UPDATE_MS)
#define NPWM_SPI_HZ 1000000        // запись в регистры ~0,1 мс (при 100 кГц — ~1 мс)
#define NPWM_MERGE_US 60           // гашение ближе этого к текущей записи делается в ней же
#define BANIM_RAMP_MS 250          // плавный вход в анимацию и выход из неё (без скачка 100 % <-> фон)

#ifdef IN_14
#define NIXIE_WORDS 3
#else
#define NIXIE_WORDS 2
#endif

hw_timer_t* npwmTimer = NULL;
TaskHandle_t npwmTaskHandle = NULL;
portMUX_TYPE npwmMux = portMUX_INITIALIZER_UNLOCKED;
// буфер актуального времени — готовит UpdateDisplay (loop1)
uint32_t npwmDigit[6][NIXIE_WORDS];  // катоды цифры каждой лампы
uint32_t npwmDots[6][NIXIE_WORDS];   // её точки (анимация точек идёт без задержки)
uint32_t npwmExtra[NIXIE_WORDS];     // символьные лампы °C, %, +, −
volatile bool banimWanted = false;   // loop1: анимация должна работать сейчас
volatile bool banimFastStop = false; // выключить сразу, без плавного выхода (эффекты со своим ШИМ)
volatile bool npwmActive = false;    // вывод ведёт npwmTask, UpdateDisplay только готовит кадр
volatile uint32_t banimSecUs = 0;    // micros() начала текущей секунды (loop1)
volatile uint32_t banimSecSeq = 0;   // номер секунды — по его смене задача видит новую секунду
volatile int banimSecond = 0;        // сама секунда (чётность — направление «туда-обратно»)
BrightAnimParams banimParams;        // параметры (задача пересчитывает из настроек каждый кадр)
volatile uint32_t npwmLateMax = 0;   // диагностика: наибольшее опоздание события ШИМ, мкс,
volatile byte npwmLateSec = 0;       //   на какой секунде минуты оно было
volatile uint32_t npwmTimeouts = 0;  //   и сколько раз будильник не сработал (loop1 пишет в журнал)
// Удержание на время записи во флеш: оба ядра стоят десятки мс, программный ШИМ замирает, и лампы
// застыли бы полностью горящими или погасшими (вспышка / моргание всего дисплея). Перед записью
// задача включает все лампы, а их среднюю яркость задаёт аппаратным ШИМ — он работает и во время записи.
volatile bool npwmHoldReq = false;
volatile bool npwmHolding = false;
volatile uint16_t npwmHoldScale = 32768;   // доля общей яркости на время удержания (brightness.h)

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

// Будильник через us мкс по свободно бегущему счётчику таймера (не сбрасывается).
// false — событие уже наступило или будильник мог не успеть взвестись: ждать нельзя, обработать сразу.
// (Раньше счётчик обнулялся и будильник ставился на 15 мкс: если задачу в этот момент вытесняли,
// счётчик проскакивал значение будильника, прерывание терялось и вывод замирал на 20 мс —
// все лампы на это время застывали полностью горящими или погасшими.)
static bool npwmArm(int32_t us)
{
  if (us < 25) return false;
  uint64_t due = timerRead(npwmTimer) + (uint64_t)us;
  timerAlarmWrite(npwmTimer, due, false);
  timerAlarmEnable(npwmTimer);
  return timerRead(npwmTimer) + 10 < due;
}

static inline bool sameWords(const uint32_t* a, const uint32_t* b)
{
  for (byte j = 0; j < NIXIE_WORDS; j++) if (a[j] != b[j]) return false;
  return true;
}

void npwmTask(void* pv)
{
  BrightAnimParams& p = banimParams;
  TubeAnim tube[6];
  uint32_t onUs[6] = {0};
  uint32_t digit[6][NIXIE_WORDS], dots[6][NIXIE_WORDS], ex[NIXIE_WORDS];
  uint32_t shown[6][NIXIE_WORDS];           // буфер отображения: цифры, которые сейчас на лампах
  bool pending[6] = {false};                // назначен импульс волны
  uint32_t flashAt[6] = {0};                // случайные вспышки: когда следующая
  byte lastMode = 0xFF;
  byte rndMode = 0xFF;                      // режим, выбранный «Случайным»
  uint32_t pendingAt[6] = {0};
  uint32_t last[NIXIE_WORDS];
  bool haveLast = false;
  uint32_t frameStart = 0, lastSeq = 0;
  bool wait = true;
  uint32_t dueAt = 0;   // когда должно было наступить ожидаемое событие (для диагностики)
  int32_t k = 0;   // доля анимации, Q15: 0 — все лампы 100 %, 32768 — анимация полностью
  // Смена общей яркости при входе в анимацию / выходе (ручная <-> по датчику): аппаратный ШИМ меняется
  // сразу, а уровни ламп компенсируются, чтобы видимая яркость шла плавно от одного состояния к другому:
  // уровень = (1 − x)·fullQ + x·уровень_анимации·animQ, x = k / 32768 (без смены оба = 1,0).
  uint32_t fullQ = 32768, animQ = 32768;
  bool wasWanted = false;
  const int32_t kStep = 32768L * NPWM_PERIOD_US / (BANIM_RAMP_MS * 1000L);
  for (;;) {
    if (!npwmActive) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      if (!npwmActive) continue;
      // запуск: все лампы на фоне в покое, на лампах — актуальные цифры
      brightAnimSetParams(p, mydata.wave_min, mydata.anim_peak, mydata.wave_attack, mydata.wave_decay, mydata.wave_step, mydata.anim_power);
      for (byte i = 0; i < 6; i++) { tubeAnimReset(tube[i], p); pending[i] = false; }
      fullQ = animQ = 32768;
      wasWanted = false;
      lastMode = 0xFF;   // случайные вспышки — разбросать заново
      portENTER_CRITICAL(&npwmMux);
      memcpy(shown, npwmDigit, sizeof(shown));
      lastSeq = banimSecSeq;
      portEXIT_CRITICAL(&npwmMux);
      frameStart = micros() - NPWM_PERIOD_US;   // сразу новый кадр
      haveLast = false;
      wait = true;
      dueAt = micros();
      k = 0;
    } else if (wait) {
      // таймаут 2 мс — страховка, если прерывание всё же потерялось
      bool woke = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2)) != 0;
      int32_t late = (int32_t)(micros() - dueAt);
      if (!woke && late > 500) npwmTimeouts++;   // таймаут до срока события — штатный, не сбой
      if (late > (int32_t)npwmLateMax) { npwmLateMax = late; npwmLateSec = second; }
    }
    if (npwmHoldReq) {
      // удержание (запись во флеш): все лампы горят, средняя яркость — аппаратным ШИМ
      uint32_t sum = 0;
      for (byte i = 0; i < 6; i++) sum += onUs[i];
      uint32_t scale = sum * 32768UL / (6UL * NPWM_PERIOD_US);
      npwmHoldScale = scale > 32768 ? 32768 : (uint16_t)scale;
      uint32_t w[NIXIE_WORDS];
      for (byte j = 0; j < NIXIE_WORDS; j++) { w[j] = ex[j]; for (byte i = 0; i < 6; i++) w[j] |= shown[i][j] | dots[i][j]; }
      if (bright_duty >= 0) ledcWrite(PWM_CHANNEL, nixiePwmValue(((uint32_t)bright_duty * npwmHoldScale) >> 15));
      nixieWrite(w, NPWM_SPI_HZ);
      npwmHolding = true;
      while (npwmHoldReq) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
      npwmHoldScale = 32768;
      if (bright_duty >= 0) ledcWrite(PWM_CHANNEL, nixiePwmValue(bright_duty));
      npwmHolding = false;
      frameStart = micros() - NPWM_PERIOD_US;
      haveLast = false;
      wait = true;
      dueAt = micros();
      continue;
    }
    uint32_t now = micros();
    if (now - frameStart >= NPWM_PERIOD_US) {
      // ---- новый кадр (каждые 5 мс): снимок буфера времени и расчёт яркости ламп ----
      frameStart += NPWM_PERIOD_US;
      if (now - frameStart >= NPWM_PERIOD_US) frameStart = now;
      portENTER_CRITICAL(&npwmMux);
      memcpy(digit, npwmDigit, sizeof(digit));
      memcpy(dots, npwmDots, sizeof(dots));
      memcpy(ex, npwmExtra, sizeof(ex));
      uint32_t secUs = banimSecUs, seq = banimSecSeq;
      int sec = banimSecond;
      portEXIT_CRITICAL(&npwmMux);
      bool wanted = banimWanted;
      byte mode = mydata.anim_mode;
      if (mode == BANIM_RANDOM_MODE) {
        // новый режим — в начале минуты (и сразу, если ещё не выбран); не тот же, что был
        if (rndMode >= BANIM_RANDOM_MODE || (seq != lastSeq && sec == 0)) {
          byte r = esp_random() % (BANIM_RANDOM_MODE - (rndMode < BANIM_RANDOM_MODE ? 1 : 0));
          if (rndMode < BANIM_RANDOM_MODE && r >= rndMode) r++;
          rndMode = r;
        }
        mode = rndMode;
      } else {
        rndMode = 0xFF;
      }
      if (mode != lastMode) {
        lastMode = mode;
        // первые случайные вспышки — вразброс в ближайшие полторы секунды, а не все лампы разом
        for (byte i = 0; i < 6; i++) flashAt[i] = now + esp_random() % (BANIM_RANDOM_SPREAD_MS * 1000UL);
      }
      bool wave = mode == BANIM_WAVE_RTL || mode == BANIM_WAVE_LTR || mode == BANIM_WAVE_PING_PONG;
      bool sync = mydata.anim_sync && wave && wanted;
      brightAnimSetParams(p, mydata.wave_min, mydata.anim_peak, mydata.wave_attack, mydata.wave_decay, mydata.wave_step, mydata.anim_power);
      if (wanted != wasWanted) {
        wasWanted = wanted;
        fullQ = animQ = 32768;
        int from, to;
        if (!(banimFastStop && !wanted) && brightJump(brightTargetPct(wanted), from, to)) {
          uint32_t c = (uint32_t)from * 32768UL / (uint32_t)to;   // прежняя яркость относительно новой
          if (wanted) {
            // вход: «все лампы 100 %» при прежней яркости. Только если новая ярче: иначе обе
            // перемены и так уменьшают яркость, их даёт обычный плавный переход
            if (to > from) fullQ = c;
            else { portENTER_CRITICAL(&brightMux); bright_duty = from; brightWrite(); portEXIT_CRITICAL(&brightMux); }
          } else {
            animQ = c;   // выход: кадр анимации при прежней яркости (пик, если ярче 100 %, ограничен)
          }
        }
      }
      k = wanted ? min<int32_t>(k + kStep, 32768) : (banimFastStop ? 0 : max<int32_t>(k - kStep, 0));
      if (k == 32768) fullQ = animQ = 32768;   // вход закончен — компенсация больше не нужна
      if (k == 0 && !wanted) {
        // анимация закончилась: все лампы на 100 %, актуальные цифры; дальше выводит UpdateDisplay
        uint32_t w[NIXIE_WORDS];
        for (byte j = 0; j < NIXIE_WORDS; j++) { w[j] = ex[j]; for (byte i = 0; i < 6; i++) w[j] |= digit[i][j] | dots[i][j]; }
        nixieWrite(w, NPWM_SPI_HZ);
        npwmActive = false;
        continue;
      }
      // новая секунда: волна назначает импульсы лампам по очереди
      if (seq != lastSeq) {
        lastSeq = seq;
        if (wave && wanted) {
          bool rtl = waveRtlFor(mode, sec);
          for (byte i = 0; i < 6; i++) {
            if (pending[i]) {   // импульс прошлой волны не успел прийти (очень длинный шаг) — сразу
              tubeAnimTrigger(tube[i], now);
              if (sync) memcpy(shown[i], digit[i], sizeof(shown[i]));
            }
            pendingAt[i] = secUs + (uint32_t)waveIndex(i, rtl) * p.stepUs;
            pending[i] = true;
          }
        }
      }
      for (byte i = 0; i < 6; i++) {
        if (pending[i] && (int32_t)(now - pendingAt[i]) >= 0) {
          pending[i] = false;
          tubeAnimTrigger(tube[i], pendingAt[i]);                        // точное время прихода волны
          if (sync) memcpy(shown[i], digit[i], sizeof(shown[i]));      // цифра меняется вместе с волной
        }
        bool changed = !sameWords(shown[i], digit[i]);
        if (mode == BANIM_CHANGED_DIGITS && wanted && changed) tubeAnimTrigger(tube[i], now);   // вспышка
        if (mode == BANIM_RANDOM_FLASH && wanted) {
          int32_t until = (int32_t)(flashAt[i] - now);
          if (until <= 0) {
            tubeAnimTrigger(tube[i], now);
            flashAt[i] = now + randomFlashGapUs(esp_random(), p);
          } else if ((uint32_t)until > p.attackUs + p.decayUs + BANIM_RANDOM_SPREAD_MS * 1000UL) {
            flashAt[i] = now;   // параметры уменьшили — не ждать по старым
          }
        }
        if (!sync && changed) memcpy(shown[i], digit[i], sizeof(shown[i]));   // без синхронизации — сразу
        uint32_t lvl = tubeAnimUpdate(tube[i], now, p);
        // плавный вход / выход (с компенсацией смены общей яркости)
        uint64_t mix = (uint64_t)(32768 - k) * fullQ + (((uint64_t)lvl * animQ) >> 15) * (uint32_t)k;
        lvl = (uint32_t)(mix >> 15);
        if (lvl > 32768) lvl = 32768;
        onUs[i] = (lvl * NPWM_PERIOD_US) >> 15;
      }
    }
    // ---- какие лампы горят в этот момент кадра ----
    uint32_t t = micros() - frameStart;
    uint32_t w[NIXIE_WORDS];
    for (byte j = 0; j < NIXIE_WORDS; j++) w[j] = ex[j];
    uint32_t next = NPWM_PERIOD_US;
    for (byte i = 0; i < 6; i++) {
      if (onUs[i] >= NPWM_PERIOD_US || onUs[i] > t + NPWM_MERGE_US) {
        for (byte j = 0; j < NIXIE_WORDS; j++) w[j] |= shown[i][j] | dots[i][j];
        if (onUs[i] < next) next = onUs[i];
      }
    }
    if (!haveLast || !sameWords(w, last)) {
      nixieWrite(w, NPWM_SPI_HZ);
      memcpy(last, w, sizeof(w));
      haveLast = true;
    }
    dueAt = frameStart + next;
    wait = npwmArm((int32_t)(dueAt - micros()));
    if (!wait) ulTaskNotifyTake(pdTRUE, 0);   // сбросить возможное уведомление от прошлого будильника
  }
}

// Вызывать вокруг записи во флеш (из любой задачи). Задача ШИМ приоритетнее loop1 на том же ядре,
// поэтому удержание наступает сразу; ожидание — не больше 20 мс.
void npwmHoldBegin()
{
  if (!npwmActive || !npwmTaskHandle) return;
  npwmHoldReq = true;
  xTaskNotifyGive(npwmTaskHandle);
  for (byte i = 0; i < 20 && !npwmHolding && npwmActive; i++) vTaskDelay(1);
}

void npwmHoldEnd()
{
  if (!npwmHoldReq) return;
  npwmHoldReq = false;
  if (npwmTaskHandle) xTaskNotifyGive(npwmTaskHandle);
}

// Эффекты переходов со своим программным ШИМ (кроссфейд режимов, затухание, кроссфейд цифр) чередуют
// кадры через UpdateDisplay с паузами в микросекунды. Пока выводом управляет задача ШИМ (плавный выход
// 250 мс после смены режима), такие кадры она подхватывала бы раз в 5 мс — эффект превращался в мелькание.
// Поэтому перед ними анимация выключается сразу (не дольше 20 мс).
void npwmStopNow()
{
  if (!npwmActive || !npwmTaskHandle) return;
  banimWanted = false;
  banimFastStop = true;
  xTaskNotifyGive(npwmTaskHandle);
  for (byte i = 0; i < 20 && npwmActive; i++) vTaskDelay(1);
}

void npwmInit()
{
  banimParams.lutPowerX10 = 0;
  npwmTimer = timerBegin(0, 80, true);   // 1 мкс
  timerAttachInterrupt(npwmTimer, &npwmIsr, true);
  xTaskCreatePinnedToCore(npwmTask, "npwm", 4096, NULL, 5, &npwmTaskHandle, 1);
}
#else
void npwmHoldBegin() {}   // IV-13 / IV-20: программного ШИМ нет
void npwmStopNow() {}
void npwmHoldEnd() {}
#endif
