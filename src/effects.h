void CrossFade()
{
  npwmStopNow();
  int time1 = 4020;
  int time2 = 0;
  int hourchange, minutecgange, secondchange;
  int ct_sum = 60;
  int delta = 67;

  log_add('A', "XFADE start disp=%d timeon=%d old=%02d:%02d:%02d cur=%02d:%02d:%02d new=%02d:%02d:%02d",
          display, timeon,
          old_hour, old_minute, old_second, hour, minute, second,
          newhour, newminute, newsecond);
  log_add('A', "XFADE Nixie=%d%d:%d%d:%d%d Buf=%d%d:%d%d:%d%d",
          Nixie[0], Nixie[1], Nixie[2], Nixie[3], Nixie[4], Nixie[5],
          NixieBuffer[0], NixieBuffer[1], NixieBuffer[2], NixieBuffer[3], NixieBuffer[4], NixieBuffer[5]);

  for (int ct = 0; ct < ct_sum; ct++) {
    Nixie[0] = old_hour / 10;
    Nixie[1] = old_hour % 10;
    Nixie[2] = old_minute / 10;
    Nixie[3] = old_minute % 10;
    Nixie[4] = old_second / 10;
    Nixie[5] = old_second % 10;
    UpdateDisplay();
    delayMicroseconds(time1);
    time1 = time1 - delta;

    if ((display == 0) && timeon) {
      hourchange = hour;
      minutecgange = minute;
      secondchange = second;
    } else {
      hourchange = newhour;
      minutecgange = newminute;
      secondchange = newsecond;
    }

    Nixie[0] = hourchange / 10;
    Nixie[1] = hourchange % 10;
    Nixie[2] = minutecgange / 10;
    Nixie[3] = minutecgange % 10;
    Nixie[4] = secondchange / 10;
    Nixie[5] = secondchange % 10;
    UpdateDisplay();
    delayMicroseconds(time2);
    time2 = time2 + delta;
  }

  if ((display == 0) && timeon) {
    old_second = second;
    old_minute = minute;
    old_hour = hour;
  } else {
    old_second = newsecond;
    old_minute = newminute;
    old_hour = newhour;
  }

  log_add('A', "XFADE done Nixie=%d%d:%d%d:%d%d",
          Nixie[0], Nixie[1], Nixie[2], Nixie[3], Nixie[4], Nixie[5]);
}

// ---------- Затухание: меняющиеся лампы плавно гаснут, затем плавно загораются новой цифрой ----------
// Яркость отдельной лампы задаёт программный ШИМ: за период FADE_PERIOD_US лампа часть времени
// показывает цифру, остальное — погашена (общую яркость по-прежнему задаёт аппаратный ШИМ).
// Яркость меняется по шкале ощущения (lum16, как регулировка яркости), поэтому затухание равномерное.
// Чтобы короткие включения в начале и конце были точными, SPI на это время ускоряется: при 100 кГц
// одна запись в регистры длится ~1 мс, при 1 МГц — ~0,1 мс.
#define FADE_STEP_MS 200        // длительность затухания и длительность разгорания
#define FADE_PERIOD_US 5000     // период программного ШИМ: 200 Гц, без заметного мерцания
#define FADE_SPI_HZ 1000000

static void fadeShow(const int* digits)
{
  for (byte i = 0; i < 6; i++) Nixie[i] = digits[i];
  UpdateDisplay();
}

// lit — цифры, у которых меняющиеся лампы горят; dark — те же лампы погашены. out — гаснет или разгорается
static void fadePhase(const int* lit, const int* dark, bool out)
{
  const uint32_t total = FADE_STEP_MS * 1000UL;
  uint32_t xfer = 150;   // длительность одной записи в регистры, мкс (уточняется на ходу)
  uint32_t t0 = micros();
  for (;;) {
    uint32_t el = micros() - t0;
    if (el >= total) break;
    byte pct = el * 100UL / total;
    if (out) pct = 100 - pct;
    uint32_t on = (uint32_t)lum16(pct) * FADE_PERIOD_US / 65535UL;   // сколько гореть за период
    uint32_t start = micros();
    if (on > xfer / 2) {
      fadeShow(lit);
      // цифра видна с конца этой записи до конца следующей (погашенной): ждём on - xfer
      uint32_t lit_at = micros();
      if (on > xfer) while (micros() - lit_at < on - xfer) {}
    }
    uint32_t d0 = micros();
    fadeShow(dark);
    xfer = micros() - d0;
    uint32_t spent = micros() - start;
    if (spent < FADE_PERIOD_US) delayMicroseconds(FADE_PERIOD_US - spent);
  }
}

// Вызывается из loop1 в начале новой секунды (режим времени, эффект «затухание»)
void FadeDigits()
{
  npwmStopNow();
  int oldD[6], newD[6], oldDark[6], newDark[6];
  for (byte i = 0; i < 6; i++) oldD[i] = Nixie[i];
  SetNixie();
  bool any = false;
  for (byte i = 0; i < 6; i++) {
    newD[i] = Nixie[i];
    bool ch = oldD[i] != newD[i];
    any |= ch;
    oldDark[i] = ch ? 10 : oldD[i];
    newDark[i] = ch ? 10 : newD[i];
  }
  if (!any) return;
  dispSpiHz = FADE_SPI_HZ;
  fadePhase(oldD, oldDark, true);
  fadePhase(newD, newDark, false);
  dispSpiHz = 100000;
  fadeShow(newD);
}

void CrossFadeNixie()
{
  npwmStopNow();   // свой программный ШИМ: анимация яркости не должна перехватывать кадры
  int old_nixie[6];
  for (int i = 0; i < 6; i++) old_nixie[i] = Nixie[i];

  int t1 = 4020;
  int t2 = 0;
  int steps = 40;
  int delta = 100;

  log_add('A', "XFADE_NIXIE start disp=%d old_N=%d%d:%d%d:%d%d Buf=%d%d:%d%d:%d%d",
          display,
          old_nixie[0], old_nixie[1], old_nixie[2], old_nixie[3], old_nixie[4], old_nixie[5],
          NixieBuffer[0], NixieBuffer[1], NixieBuffer[2], NixieBuffer[3], NixieBuffer[4], NixieBuffer[5]);

  for (int ct = 0; ct < steps; ct++) {
    for (int i = 0; i < 6; i++) Nixie[i] = old_nixie[i];
    UpdateDisplay();
    delayMicroseconds(t1);
    t1 -= delta;

    for (int i = 0; i < 6; i++) Nixie[i] = NixieBuffer[i];
    UpdateDisplay();
    delayMicroseconds(t2);
    t2 += delta;
  }

  for (int i = 0; i < 6; i++) Nixie[i] = NixieBuffer[i];

  log_add('A', "XFADE_NIXIE done N=%d%d:%d%d:%d%d",
          Nixie[0], Nixie[1], Nixie[2], Nixie[3], Nixie[4], Nixie[5]);
}

void SwitchNumbers()
{
  if (flipInit) {
    flipInit = false;
    log_add('A', "SWNUM init N=%d%d:%d%d:%d%d B=%d%d:%d%d:%d%d",
            Nixie[0], Nixie[1], Nixie[2], Nixie[3], Nixie[4], Nixie[5],
            NixieBuffer[0], NixieBuffer[1], NixieBuffer[2], NixieBuffer[3], NixieBuffer[4], NixieBuffer[5]);
    for (int i = 0; i < 6; i++) flipIndics[i] = (Nixie[i] != NixieBuffer[i]);
  }

  if (ChangeCathodeTimer.isReady()) {
    int flipCounter = 0;
    for (int i = 0; i < 6; i++) {
      if (flipIndics[i]) {
        if (NixieBuffer[i] >= 10) {
          Nixie[i] = 10;
          flipIndics[i] = false;
          log_add('A', "SWNUM idx=%d blank", i);
        } else {
          if (Nixie[i] >= 10) Nixie[i] = 9;
          else Nixie[i]--;
          if (Nixie[i] < 0) Nixie[i] = 9;
          if (Nixie[i] == NixieBuffer[i]) {
            flipIndics[i] = false;
            log_add('A', "SWNUM idx=%d target=%d", i, NixieBuffer[i]);
          }
        }
      } else {
        flipCounter++;
      }
    }
    if (flipCounter == 6) flipInit = true;
  }
}

void shuffle(int* arr, int len)
{
  for (int i = len - 1; i > 0; i--) {
    int j = rand() % (i + 1);
    int tmp = arr[j];
    arr[j] = arr[i];
    arr[i] = tmp;
  }
}

void flip_nixiebuffer()
{
  if (display == 0) {
    newhour = hour;
    newminute = minute;
    newsecond = second;
    SetNixieBufer();
    log_add('A', "FLIPBUF time B=%d%d:%d%d:%d%d new=%02d:%02d:%02d",
            NixieBuffer[0], NixieBuffer[1], NixieBuffer[2], NixieBuffer[3], NixieBuffer[4], NixieBuffer[5],
            newhour, newminute, newsecond);
    return;
  }

  byte dropdownIdx = mydata.autoshow_select[display];
  byte si = dropdownIdx < sizeof(autoshow_value_map) ? autoshow_value_map[dropdownIdx] : AUTOSHOW_SRC_NONE;
  for (byte i = 0; i < 6; i++) NixieBuffer[i] = 10;

  long value = sensorDisplayValue;
  if (value < 0) value = -value;
  byte digits = sensorDisplayDigits;
  if (digits == 0) digits = 1;
  if (digits > 6) digits = 6;
  byte start = (6 - digits) / 2;
#if !defined(IV_13) && !defined(IV_20)
  if (digits == 1) start = 3;   // IN-14 / IN-18: одна цифра (например, -1 °C) — во второй лампе минут
#endif
  for (int pos = start + digits - 1; pos >= start; pos--) {
    NixieBuffer[pos] = value % 10;
    value /= 10;
  }

  log_add('A', "FLIPBUF sensor slot=%d sensor=%d raw=%d digits=%d B=%d%d:%d%d:%d%d",
          display, si, sensorDisplayValue, digits,
          NixieBuffer[0], NixieBuffer[1], NixieBuffer[2], NixieBuffer[3], NixieBuffer[4], NixieBuffer[5]);
}

const char* modeStateName(DisplayModeState state)
{
  switch (state) {
    case MODE_TIME: return "TIME_HOLD";
    case MODE_TIME_OFF: return "TIME_OFF";
    case MODE_SENSOR_ON: return "SENSOR_ON";
    case MODE_SENSOR_HOLD: return "SENSOR_HOLD";
    case MODE_SENSOR_OFF: return "SENSOR_OFF";
    case MODE_TIME_ON: return "TIME_ON";
  }
  return "UNKNOWN";
}

void logModeDigits(const char* tag)
{
  log_add('S', "%s st=%s disp=%d tr=%d->%d off=%d on=%d C=%d to=%d N=%d%d:%d%d:%d%d B=%d%d:%d%d:%d%d",
          tag, modeStateName(displayState), display, transitionFromDisplay, transitionToDisplay,
          off_effects, on_effects, Counter, timeon,
          Nixie[0], Nixie[1], Nixie[2], Nixie[3], Nixie[4], Nixie[5],
          NixieBuffer[0], NixieBuffer[1], NixieBuffer[2], NixieBuffer[3], NixieBuffer[4], NixieBuffer[5]);
}

byte pickDisplayModeEffect()
{
  if (mydata.animdots == 0) return random(1, 13);
  if (mydata.animdots > 12) return 1;
  return mydata.animdots;
}

const char* modeAnimName(byte effect)
{
  switch (effect) {
    case 1: return "LTR";
    case 2: return "RTL";
    case 3: return "CENTER";
    case 4: return "OUTWARD";
    case 5: return "RANDOM";
    case 6: return "EVEN_ODD";
    case 7: return "ODD_EVEN";
    case 8: return "SWITCH";
    case 9: return "FADE";
    case 10: return "SCROLL_LTR";
    case 11: return "SCROLL_RTL";
    case 12: return "RND_DIGITS";
  }
  return "UNKNOWN";
}

void setMoveIntervalForEffect(byte effect)
{
  mooveNixie.setInterval(120);
  if (effect == 5) mooveNixie.setInterval(90);
  if (effect == 6 || effect == 7) mooveNixie.setInterval(110);
  if (effect == 12) mooveNixie.setInterval(60);
}

void startHoldTimerForCurrentDisplay()
{
  uint32_t intervalSec = (display == 0) ? mydata.autoshow_min : mydata.autoshow_select_sec[display];
  if (intervalSec < 1) intervalSec = 1;
  SwitchDisplayTimer.setInterval(intervalSec * 1000UL);
  SwitchDisplayTimer.start();
  modeHoldStarted = millis();
  log_add('S', "HOLD_START st=%s disp=%d sec=%lu", modeStateName(displayState), display, (unsigned long)intervalSec);
  logModeDigits("HOLD_START_DIGITS");
}

void beginModeOffTransition(byte fromDisplay, byte toDisplay, DisplayModeState offState)
{
  transitionFromDisplay = fromDisplay;
  transitionToDisplay = toDisplay;
  display = toDisplay;
  displayState = offState;
  timeon = false;
  flip_switch = true;
  on_effects = 0;
  off_effects = pickDisplayModeEffect();
  activeTransitionEffect = off_effects;
  Counter = 0;
#if defined(IV_13) || defined(IV_20)
  if (off_effects == 1 || off_effects == 2 || off_effects == 3) Counter = 5;
#endif
  SwitchDisplayTimer.stop();
  setMoveIntervalForEffect(off_effects);
  log_add('S', "OFF_START st=%s from=%d to=%d off=%d/%s menu=%d", modeStateName(displayState), fromDisplay, toDisplay, off_effects, modeAnimName(off_effects), mydata.animdots);
  logModeDigits("OFF_START_DIGITS");
}

int transitionIndexForEffect(byte effect, int step)
{
  static const byte centerOrder[6] = {0, 5, 1, 4, 2, 3};
  static const byte outwardOrder[6] = {2, 3, 1, 4, 0, 5};
  static const byte evenOddOrder[6] = {0, 2, 4, 1, 3, 5};
  static const byte oddEvenOrder[6] = {1, 3, 5, 0, 2, 4};

  if (effect == 2) return 5 - step;
  if (effect == 3) return centerOrder[step];
  if (effect == 4) return outwardOrder[step];
  if (effect == 5) return rand_arr[step];
  if (effect == 12) return rand_arr[step];
  if (effect == 6) return evenOddOrder[step];
  if (effect == 7) return oddEvenOrder[step];
  return step;
}

void prepareNextOnEffect()
{
  flip_nixiebuffer();
  on_effects = off_effects ? off_effects : activeTransitionEffect;
  if (on_effects == 0) on_effects = pickDisplayModeEffect();
  activeTransitionEffect = on_effects;
  Counter = 0;
  flip_switch = true;
  setMoveIntervalForEffect(on_effects);
  displayState = (display == 0) ? MODE_TIME_ON : MODE_SENSOR_ON;
  log_add('S', "ON_START st=%s from=%d to=%d on=%d/%s menu=%d", modeStateName(displayState), transitionFromDisplay, transitionToDisplay, on_effects, modeAnimName(on_effects), mydata.animdots);
  logModeDigits("ON_START_DIGITS");
}

void completeOnEffect()
{
  for (int i = 0; i < 6; i++) Nixie[i] = NixieBuffer[i];
  on_effects = 0;
  Counter = 0;
  flip_switch = true;
  timeon = (display == 0);
  displayState = (display == 0) ? MODE_TIME : MODE_SENSOR_HOLD;
  log_add('S', "ON_DONE st=%s disp=%d timeon=%d", modeStateName(displayState), display, timeon);
  logModeDigits("ON_DONE_DIGITS");
  startHoldTimerForCurrentDisplay();
}

#if defined(IV_13) || defined(IV_20)
void iv13SwitchEffects()
{
  if (!mooveNixie.isReady()) return;
  if (off_effects == 1) {
    for (byte i = 0; i < 5; i++) Nixie[i] = Nixie[i + 1];
    Nixie[5] = 10;
    Counter--;
    if (Counter < 0) {
      off_effects = 0;
      prepareNextOnEffect();
      on_effects = 1;
      Counter = 0;
    }
    return;
  }
  if (on_effects == 1) {
    for (byte i = 0; i <= Counter && i < 6; i++) Nixie[(5 - Counter) + i] = NixieBuffer[i];
    Counter++;
    if (Counter > 5) completeOnEffect();
    return;
  }
  if (off_effects == 2) {
    Nixie[Counter] = 10;
    if (Counter == 0) {
      off_effects = 0;
      prepareNextOnEffect();
      on_effects = 2;
      Counter = 0;
    } else {
      Counter--;
    }
    return;
  }
  if (on_effects == 2) {
    Nixie[5 - Counter] = NixieBuffer[5 - Counter];
    Counter++;
    if (Counter == 6) completeOnEffect();
    return;
  }
  if (off_effects == 3) {
    Nixie[5 - Counter] = 10;
    if (Counter == 0) {
      off_effects = 0;
      prepareNextOnEffect();
      on_effects = 3;
      Counter = 0;
    } else {
      Counter--;
    }
    return;
  }
  if (on_effects == 3) {
    Nixie[Counter] = NixieBuffer[Counter];
    Counter++;
    if (Counter == 6) completeOnEffect();
    return;
  }
  if (off_effects == 5) {
    if (!seg_anim_active) {
      seg_anim_active = true;
      set_dec_buffer();
#ifdef IV_20
      for (byte i = 0; i < 6; i++) seg_current[i] = iv20_tube_buffer[i];
#else
      for (byte i = 0; i < 6; i++) seg_current[i] = dec_buffer[i];
#endif
    }
    byte any = 0;
    for (byte i = 0; i < 6; i++) {
#ifdef IV_20
      uint16_t pat = seg_current[i] & ~IV20_SEG_DOT;
#else
      uint16_t pat = seg_current[i] & ~1UL;
#endif
      if (pat) {
        any = 1;
        byte bit = randomPatternBit(pat);
        seg_current[i] &= ~(1UL << bit);
      }
    }
#ifdef IV_20
    for (byte i = 0; i < 6; i++) iv20_tube_buffer[i] = seg_current[i];
#else
    for (byte i = 0; i < 6; i++) dec_buffer[i] = seg_current[i];
#endif
    if (!any) {
      off_effects = 0;
      prepareNextOnEffect();
      on_effects = 5;
      seg_inited = false;
      memset(dec_buffer, 0, sizeof(dec_buffer));
#ifdef IV_20
      memset(iv20_tube_buffer, 0, sizeof(iv20_tube_buffer));
#endif
      Counter = 0;
    }
    return;
  }
  if (on_effects == 5) {
    seg_anim_active = true;
    if (!seg_inited) {
      char target[7];
      iv13CharsFromNixie(NixieBuffer, target, true, true);
      for (byte i = 0; i < 6; i++) {
        seg_current[i] = 0;
#ifdef IV_20
        seg_target[i] = getCharCode(target[i]) & ~IV20_SEG_DOT;
#else
        seg_target[i] = getCharCode(target[i]) & ~1UL;
#endif
      }
      memset(dec_buffer, 0, sizeof(dec_buffer));
#ifdef IV_20
      memset(iv20_tube_buffer, 0, sizeof(iv20_tube_buffer));
#endif
      seg_inited = true;
    }
    byte done = 1;
    for (byte i = 0; i < 6; i++) {
      if (seg_current[i] != seg_target[i]) {
        done = 0;
        uint16_t diff = seg_target[i] & ~seg_current[i];
        byte bit = randomPatternBit(diff);
        seg_current[i] |= (1UL << bit);
      }
    }
#ifdef IV_20
    for (byte i = 0; i < 6; i++) iv20_tube_buffer[i] = seg_current[i];
#else
    for (byte i = 0; i < 6; i++) dec_buffer[i] = seg_current[i];
#endif
    if (done) {
      seg_anim_active = false;
      seg_inited = false;
      completeOnEffect();
    }
    return;
  }
}
#endif

void switch_effects()
{
#if defined(IV_13) || defined(IV_20)
  if (off_effects == 1 || off_effects == 2 || off_effects == 3 || off_effects == 5 || on_effects == 1 || on_effects == 2 || on_effects == 3 || on_effects == 5) {
    iv13SwitchEffects();
    return;
  }
#endif
  if (on_effects == 8) {
    SwitchNumbers();
    bool done = true;
    for (int i = 0; i < 6; i++) if (Nixie[i] != NixieBuffer[i]) { done = false; break; }
    if (done) {
      on_effects = 0;
      completeOnEffect();
    }
    return;
  }

  if (on_effects == 9) {
    CrossFadeNixie();
    on_effects = 0;
    completeOnEffect();
    return;
  }

  if (!mooveNixie.isReady()) return;

  if (off_effects == 10 || off_effects == 11) {
    static byte saved[6];
    if (Counter == 0) {
      for (int i = 0; i < 6; i++) saved[i] = Nixie[i];
      flip_nixiebuffer();
      log_add('A', "SCROLL init eff=%d/%s old=%d%d:%d%d:%d%d new=%d%d:%d%d:%d%d",
              off_effects, modeAnimName(off_effects),
              saved[0], saved[1], saved[2], saved[3], saved[4], saved[5],
              NixieBuffer[0], NixieBuffer[1], NixieBuffer[2],
              NixieBuffer[3], NixieBuffer[4], NixieBuffer[5]);
    }

    byte t = Counter;
    if (t < 7) {
      // Scroll out (0-6): old → blank
      for (int i = 0; i < 6; i++) {
        if (off_effects == 10) {
          Nixie[i] = (i < 6 - t) ? saved[i + t] : 10;
        } else {
          Nixie[i] = (i < t) ? 10 : saved[i - t];
        }
      }
    } else {
      // Scroll in (7-12): content slides in from the edge
      byte sub = t - 6; // 1..6
      if (off_effects == 10) {
        for (int i = 0; i < 6; i++) {
          Nixie[i] = (i < 6 - sub) ? 10 : NixieBuffer[i - (6 - sub)];
        }
      } else {
        for (int i = 0; i < 6; i++) {
          Nixie[i] = (i < sub) ? NixieBuffer[6 - sub + i] : 10;
        }
      }
    }

    log_add('A', "SCROLL t=%d N=%d%d:%d%d:%d%d", t,
            Nixie[0], Nixie[1], Nixie[2], Nixie[3], Nixie[4], Nixie[5]);

    Counter++;
    if (Counter > 12) {
      byte doneEffect = off_effects;
      off_effects = 0;
      on_effects = 0;
      Counter = 0;
      activeTransitionEffect = doneEffect;
      timeon = (display == 0);
      displayState = (display == 0) ? MODE_TIME : MODE_SENSOR_HOLD;
      log_add('S', "SCROLL_DONE st=%s disp=%d eff=%d/%s",
              modeStateName(displayState), display, doneEffect, modeAnimName(doneEffect));
      logModeDigits("SCROLL_DONE_DIGITS");
      startHoldTimerForCurrentDisplay();
    }
    return;
  }

  if (off_effects == 8 || off_effects == 9) {
    byte doneEffect = off_effects;
    log_add('A', "OFF_SKIP st=%s off=%d/%s", modeStateName(displayState), doneEffect, modeAnimName(doneEffect));
    off_effects = 0;
    activeTransitionEffect = doneEffect;
    Counter = 0;
    flip_switch = true;
    flip_nixiebuffer();
    on_effects = doneEffect;
    displayState = (display == 0) ? MODE_TIME_ON : MODE_SENSOR_ON;
    if (on_effects == 8) flipInit = true;
    log_add('S', "ON_START st=%s from=%d to=%d on=%d/%s", modeStateName(displayState), transitionFromDisplay, transitionToDisplay, on_effects, modeAnimName(on_effects));
    logModeDigits("ON_START_DIGITS");
    return;
  }

  if (on_effects == 12) {
    static int order[6];
    static int curIdx;
    int t = -1;
    if (Counter == 0) {
      for (int i = 0; i < 6; i++) order[i] = rand_arr[i];
      shuffle(order, 6);
      curIdx = 0;
      log_add('A', "RND_SWITCH init order=%d,%d,%d,%d,%d,%d", order[0], order[1], order[2], order[3], order[4], order[5]);
    }

    if (curIdx < 6) {
      t = order[curIdx];
      if (NixieBuffer[t] >= 10) {
        Nixie[t] = 10;
        curIdx++;
      } else {
        if (Nixie[t] >= 10) Nixie[t] = 9;
        else if (Nixie[t] > 0) Nixie[t]--;
        else Nixie[t] = 9;
        if (Nixie[t] == NixieBuffer[t]) curIdx++;
      }
    }
    log_add('A', "RND_SWITCH step=%d idx=%d/6 t=%d val=%d tgt=%d", Counter, curIdx, t, (t >=0)?Nixie[t]:-1, (t >=0)?NixieBuffer[t]:-1);

    Counter++;
    if (curIdx >= 6) completeOnEffect();
    return;
  }

  if (off_effects > 0) {
    if (Counter == 0 && (off_effects == 5 || off_effects == 12) && flip_switch) {
      flip_switch = false;
      shuffle(rand_arr, 6);
      log_add('A', "OFF_ORDER random=%d,%d,%d,%d,%d,%d", rand_arr[0], rand_arr[1], rand_arr[2], rand_arr[3], rand_arr[4], rand_arr[5]);
    } else if (Counter == 0 && flip_switch) {
      flip_switch = false;
      log_add('A', "OFF_ORDER effect=%d/%s", off_effects, modeAnimName(off_effects));
    }

    int idx = transitionIndexForEffect(off_effects, Counter);
    if (idx < 0) idx = 0;
    if (idx > 5) idx = 5;
    Nixie[idx] = 10;
    log_add('A', "OFF_STEP st=%s off=%d step=%d idx=%d N=%d%d:%d%d:%d%d",
            modeStateName(displayState), off_effects, Counter + 1, idx,
            Nixie[0], Nixie[1], Nixie[2], Nixie[3], Nixie[4], Nixie[5]);

    Counter++;
    if (Counter >= 6) {
      byte doneEffect = off_effects;
      log_add('A', "OFF_DONE st=%s off=%d/%s from=%d to=%d", modeStateName(displayState), doneEffect, modeAnimName(doneEffect), transitionFromDisplay, transitionToDisplay);
      off_effects = 0;
      activeTransitionEffect = doneEffect;
      Counter = 0;
      flip_switch = true;
      prepareNextOnEffect();
    }
    return;
  }

  if (on_effects > 0) {
    if (Counter == 0 && on_effects == 5 && flip_switch) {
      flip_switch = false;
      shuffle(rand_arr, 6);
      log_add('A', "ON_ORDER random=%d,%d,%d,%d,%d,%d", rand_arr[0], rand_arr[1], rand_arr[2], rand_arr[3], rand_arr[4], rand_arr[5]);
    } else if (Counter == 0 && flip_switch) {
      flip_switch = false;
      log_add('A', "ON_ORDER effect=%d/%s", on_effects, modeAnimName(on_effects));
    }

    int idx = transitionIndexForEffect(on_effects, Counter);
    if (idx < 0) idx = 0;
    if (idx > 5) idx = 5;
    Nixie[idx] = NixieBuffer[idx];
    log_add('A', "ON_STEP st=%s on=%d step=%d idx=%d N=%d%d:%d%d:%d%d B=%d%d:%d%d:%d%d",
            modeStateName(displayState), on_effects, Counter + 1, idx,
            Nixie[0], Nixie[1], Nixie[2], Nixie[3], Nixie[4], Nixie[5],
            NixieBuffer[0], NixieBuffer[1], NixieBuffer[2], NixieBuffer[3], NixieBuffer[4], NixieBuffer[5]);

    Counter++;
    if (Counter >= 6) completeOnEffect();
    return;
  }
}
