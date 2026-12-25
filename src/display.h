// Индикаторы: драйверы HV5522 / HV5222, символы IV-13 / IV-20, анимации точек, вывод цифр
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

// Текущая анимация точек: выбранная в настройках, а при «случайной» — одна из первых трёх, раз в минуту
// (сохранённую настройку не трогает)
void dotsAnimUpdate()
{
  if (mydata.iv13_dots_anim != DOTS_ANIM_RANDOM) dots_anim_cur = mydata.iv13_dots_anim;
  else if (dots_anim_cur > 2 || DotRandomTimer.isReady()) dots_anim_cur = random(0, 3);
}

#if defined(IV_13) || defined(IV_20)
uint16_t getCharCode(char symb)
{
  uint8_t code = (uint8_t)symb;
  if (code < 32 || code > 176) return 0;
  if (code >= 97 && code <= 175) {
    if (code <= 122) code -= 32;
    else code -= 26;
  }
  if (code == 176) code -= 75;
#ifdef IV_20
  if (code >= '0' && code <= '9') return iv20DigitMap[code - '0'];
  if (code == '-') return IV20_SEG_MID;
  if (code == '%') return IV20_SEG_UPPER_DIAG | IV20_SEG_LOWER_DIAG;
  if (code == 'C') return IV20_SEG_TOP | IV20_SEG_UL | IV20_SEG_LL | IV20_SEG_BOTTOM;
  return 0;
#else
  return pgm_read_byte(_segCharMap + (code - 32));
#endif
}

void iv13ApplyDisplaySymbols(char out[], bool allowTransition)
{
  if (display == 0 || (!allowTransition && (off_effects != 0 || on_effects != 0))) return;

  int firstDigit = -1;
  int lastDigit = -1;
  for (byte i = 0; i < 6; i++) {
    if (out[i] >= '0' && out[i] <= '9') {
      if (firstDigit < 0) firstDigit = i;
      lastDigit = i;
    }
  }

  if (lamp_dot_hv31 && firstDigit > 0) out[firstDigit - 1] = '-';

  if (lamp_celsius_hv31 || lamp_percent_hv32) {
    char unit = lamp_percent_hv32 ? '%' : 'C';
    if (lastDigit >= 0 && lastDigit < 5) out[lastDigit + 1] = unit;
    else if (firstDigit > 0 && out[firstDigit - 1] == ' ') out[firstDigit - 1] = unit;
  }
}

void iv13CharsFromNixie(const int src[], char out[], bool symbols, bool allowTransition)
{
  for (byte i = 0; i < 6; i++) {
    if (src[i] >= 0 && src[i] <= 9) out[i] = '0' + src[i];
    else out[i] = ' ';
  }
  out[6] = '\0';
  if (!time_synced && display == 0) {
    for (byte i = 0; i < 6; i++) out[i] = '-';   // время ещё не получено с NTP
  } else if (symbols) {
    iv13ApplyDisplaySymbols(out, allowTransition);
  }
}

void set_dec_buffer()
{
  if (seg_anim_active) return;
  iv13CharsFromNixie(Nixie, buffer, true, false);
#ifdef IV_20
  for (byte i = 0; i < 6; i++) iv20_tube_buffer[i] = getCharCode(buffer[i]);
#else
  for (byte i = 0; i < 6; i++) dec_buffer[i] = getCharCode(buffer[i]);
#endif
}

#ifdef IV_20
void set_iv20_dec_buffer()
{
  memset(dec_buffer, 0, sizeof(dec_buffer));
  for (byte tube = 0; tube < 6; tube++) {
    uint16_t pattern = iv20_tube_buffer[tube];
    for (byte pin = 0; pin <= 10; pin++) {
      if (pin == 5) continue;
      if (pattern & (1UL << pin)) {
        byte bit = tube * 10 + (pin > 5 ? pin - 1 : pin);
        dec_buffer[bit >> 3] |= (1 << (bit & 7));
      }
    }
  }
}
#endif

byte randomPatternBit(uint16_t mask)
{
  byte count = 0;
  for (byte bit = 0; bit < 16; bit++) if (mask & (1UL << bit)) count++;
  if (count == 0) return 0;
  byte target = random(count);
  for (byte bit = 0; bit < 16; bit++) {
    if (mask & (1UL << bit)) {
      if (target == 0) return bit;
      target--;
    }
  }
  return 0;
}

void setTubeDot(byte tube)
{
  if (tube >= 6) return;
#ifdef IV_20
  iv20_tube_buffer[tube] |= IV20_SEG_DOT;
#else
  dec_buffer[tube] |= 0b00000001;
#endif
}

void RunDots()
{
  dotsAnimUpdate();
  if (display != 0 || !timeon) return;

  byte first = mydata.seconds_switch ? 0 : 1;
  byte last = mydata.seconds_switch ? 5 : 4;
  if (dmoove < first || dmoove > last) dmoove = dmooveright ? first : last;

  switch (dots_anim_cur) {
    case 0: {
      // бегущая: раз в секунду на соседнюю лампу, туда и обратно (как и другие анимации — по секундам).
      // Период 2*(n-1) с — 10 с для 6 ламп, 6 с для 4 — делит минуту, поэтому через 59→0 без скачка
      byte moves = last - first;
      byte k = second % (2 * moves);
      setTubeDot(k < moves ? first + k : last - (k - moves));
      break;
    }
    case 1:
      if (second & 0x01) {
        setTubeDot(2);
        setTubeDot(3);
      }
      break;
    case 2:
      if (second & 0x01) setTubeDot(2);
      else setTubeDot(3);
      break;
  }
}
#endif

#ifdef IN_14
// Точки IN-14: у каждой лампы левая и правая, позиции 0..11 слева направо (лампа = поз / 2)
void in14SetDot(byte pos)
{
  if (pos < 12) bufer[buferDot[pos]] |= (1 << DotMooveBufer[pos]);
}

// Анимация точек в режиме времени (mydata.iv13_dots_anim, общая настройка с IV):
// 0 — бегущая (за секунду через все лампы, туда и обратно), 1 — две точки-разделителя мигают,
// 2 — разделители попеременно, 3 — без точек
void in14Dots()
{
  static const byte SEP1 = 4, SEP2 = 7;   // крайние точки минутных ламп: левая у 3-й, правая у 4-й
  dotsAnimUpdate();
  switch (dots_anim_cur) {
    case 0:
      // направление задаёт loop1 в начале каждой секунды (dmooveright / dmooveleft), шаг — DotTimer
      if (DotTimer.isReady()) {
        if (dmooveright) dmoove++;
        if (dmooveleft) dmoove--;
        if (dmoove >= 11) { dmoove = 11; dmooveleft = true; dmooveright = false; }
        if (dmoove <= 0) { dmoove = 0; dmooveleft = false; dmooveright = true; }
      }
      in14SetDot(dmoove);
      break;
    case 1:
      if (second & 0x01) { in14SetDot(SEP1); in14SetDot(SEP2); }
      break;
    case 2:
      in14SetDot((second & 0x01) ? SEP2 : SEP1);
      break;
    default:
      break;
  }
}
#endif

void UpdateDisplay()
{
#if defined(IV_13) || defined(IV_20)
  set_dec_buffer();
  RunDots();
#ifdef IV_20
  set_iv20_dec_buffer();
#endif
  hspi->beginTransaction(SPISettings(dispSpiHz, MSBFIRST, SPI_MODE3));
#ifdef IV_20
  for (int8_t i = 7; i >= 0; i--) hspi->transfer(dec_buffer[i]);
#else
  for (int8_t i = 5; i >= 0; i--) hspi->transfer(dec_buffer[i]);
#endif
  hspi->endTransaction();
  CS_ON_HSPI;
  CS_OFF_HSPI;
  return;
#else
  bufer[5] = masshv5522[Nixie[5]];
  bufer[4] = masshv5522[Nixie[4]];
  bufer[3] = masshv5522[Nixie[3]];
  bufer[2] = masshv5522[Nixie[2]];
  bufer[1] = masshv5522[Nixie[1]];
  bufer[0] = masshv5522[Nixie[0]];

  // время ещё не получено (включили без сети): не показывать выдуманное время.
  // IN-14 — цифры погашены, мигают точки-разделители; у IN-18 точек нет — мигают нули
  bool noTime = !time_synced && display == 0 && !clean_active;
  if (noTime) {
    for (byte i = 0; i < 6; i++) {
#ifdef IN_14
      bufer[i] = 0;
#else
      bufer[i] = (Nixie[i] <= 9 && !(second & 1)) ? masshv5522[0] : 0;
#endif
    }
  }

  #ifdef IN_18
  if (display == 0 && timeon && !mydata.seconds_switch) {
    bufer[0] = 0;
    bufer[5] = 0;
  }
  #endif

  uint32_t dig[6];   // только катоды цифр — без точек (для анимации яркости)
  for (byte i = 0; i < 6; i++) dig[i] = (uint32_t)bufer[i];
#ifdef IN_14
  if (noTime) {
    if (!(second & 1)) { in14SetDot(4); in14SetDot(7); }   // разделители минутных ламп
  } else if ((display == 0) && timeon) in14Dots();
  else if (clean_active) {
    byte k = clean_step % 12;   // тренировка катодов: точки тоже по очереди
    in14SetDot(k);
  }
#endif

  // кадр: вклад каждой лампы отдельно — цифра и точки (для анимации яркости), символьные лампы
  uint32_t tw[6][NIXIE_WORDS], td[6][NIXIE_WORDS], ex[NIXIE_WORDS] = {0};
  for (byte i = 0; i < 6; i++) {
    nixieTubeWords(i, dig[i], tw[i]);
    nixieTubeWords(i, (uint32_t)bufer[i] & ~dig[i], td[i]);
  }
#ifdef IN_14
  if (lamp_celsius_hv31) ex[1] |= (1UL << 13);   // C
  if (lamp_percent_hv32) ex[1] |= (1UL << 12);   // %
  if (lamp_dot_hv31) ex[0] |= (1UL << 6);        // −
  if (lamp_plus_hv32) ex[0] |= (1UL << 7);       // +
#else
  if (lamp_celsius_hv31) ex[1] |= (1UL << 30);
  if (lamp_percent_hv32) ex[1] |= (1UL << 31);
  if (lamp_dot_hv31) ex[0] |= (1UL << 30);
  if (lamp_plus_hv32) ex[0] |= (1UL << 31);
#endif
  portENTER_CRITICAL(&npwmMux);
  memcpy(npwmDigit, tw, sizeof(tw));
  memcpy(npwmDots, td, sizeof(td));
  memcpy(npwmExtra, ex, sizeof(ex));
  portEXIT_CRITICAL(&npwmMux);
  if (npwmActive) return;   // выводит npwmTask

  uint32_t w[NIXIE_WORDS];
  for (byte j = 0; j < NIXIE_WORDS; j++) {
    w[j] = ex[j];
    for (byte i = 0; i < 6; i++) w[j] |= tw[i][j] | td[i][j];
  }
  nixieWrite(w, dispSpiHz);
#endif
}

void SetNixieBufer()
{
  if (mydata.seconds_switch) {
    NixieBuffer[0] = newhour / 10;
    NixieBuffer[1] = newhour % 10;
    NixieBuffer[2] = newminute / 10;
    NixieBuffer[3] = newminute % 10;
    NixieBuffer[4] = newsecond / 10;
    NixieBuffer[5] = newsecond % 10;
  } else {
    NixieBuffer[0] = 10;
    NixieBuffer[1] = newhour / 10;
    NixieBuffer[2] = newhour % 10;
    NixieBuffer[3] = newminute / 10;
    NixieBuffer[4] = newminute % 10;
    NixieBuffer[5] = 10;
  }
}

void SetNixie()
{
  if (mydata.seconds_switch) {
    Nixie[0] = hour / 10;
    Nixie[1] = hour % 10;
    Nixie[2] = minute / 10;
    Nixie[3] = minute % 10;
    Nixie[4] = second / 10;
    Nixie[5] = second % 10;
  } else {
    Nixie[0] = 10;
    Nixie[1] = hour / 10;
    Nixie[2] = hour % 10;
    Nixie[3] = minute / 10;
    Nixie[4] = minute % 10;
    Nixie[5] = 10;
  }
}
