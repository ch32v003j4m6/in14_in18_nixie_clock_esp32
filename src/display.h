// Индикаторы: драйверы HV5522 / HV5222, символы IV-13 / IV-20, анимации точек, вывод цифр
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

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
  if (display == 0 || mydata.ap_mode || (!allowTransition && (off_effects != 0 || on_effects != 0))) return;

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
  if (mydata.ap_mode) {
    for (byte i = 0; i < 6; i++) out[i] = ' ';
  } else if (!time_synced && display == 0) {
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
  // «случайная» анимация меняет только текущую, сохранённую настройку не трогает
  if (!mydata.dots_switch) dots_anim_cur = mydata.iv13_dots_anim;
  else if (DotRandomTimer.isReady()) dots_anim_cur = random(0, 3);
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
  if (!mydata.dots_switch) dots_anim_cur = mydata.iv13_dots_anim;
  else if (DotRandomTimer.isReady()) {
    dots_anim_cur = random(0, 3);   // «случайная» — без варианта «без точек»
  }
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
  uint32_t hv5222_1 = 0, hv5222_2 = 0, hv5222_3 = 0;

  bufer[5] = masshv5522[Nixie[5]];
  bufer[4] = masshv5522[Nixie[4]];
  bufer[3] = masshv5522[Nixie[3]];
  bufer[2] = masshv5522[Nixie[2]];
  bufer[1] = masshv5522[Nixie[1]];
  bufer[0] = masshv5522[Nixie[0]];

  if (mydata.ap_mode) {
    bufer[0] = bufer[1] = bufer[2] = bufer[3] = bufer[4] = bufer[5] = 0;
  }

  #ifdef IN_18
  if (display == 0 && timeon && !mydata.seconds_switch) {
    bufer[0] = 0;
    bufer[5] = 0;
  }
  #endif

#ifdef IN_14
  if ((display == 0) && timeon) in14Dots();
  else if (clean_active) {
    byte k = clean_step % 12;   // тренировка катодов: точки тоже по очереди
    in14SetDot(k);
  }
  hv5222_3 |= (bufer[5] << 20);
  hv5222_2 |= (bufer[2] << 26) | (bufer[3] << 14) | bufer[4];
  hv5222_1 |= (bufer[0] << 20) | (bufer[1] << 8) | (bufer[2] >> 6);
  if (lamp_celsius_hv31) hv5222_2 |= (1 << 13);//C
  if (lamp_percent_hv32) hv5222_2 |= (1 << 12);//%
  if (lamp_dot_hv31) hv5222_1 |= (1 << 6);//-
  if (lamp_plus_hv32) hv5222_1 |= (1 << 7);//+
#endif

  hspi->beginTransaction(SPISettings(dispSpiHz, MSBFIRST, SPI_MODE2));
  CS_OFF_HSPI;

  #ifdef IN_14
  hspi->transfer32(hv5222_3);
  hspi->transfer32(hv5222_2);
  hspi->transfer32(hv5222_1);
  #endif

  #ifdef IN_18
  hv5222_2 = (bufer[3] << 20) | (bufer[4] << 10) | bufer[5];
  hv5222_1 = (bufer[0] << 20) | (bufer[1] << 10) | bufer[2];
  if (lamp_celsius_hv31) hv5222_2 |= (1UL << 30);
  if (lamp_percent_hv32) hv5222_2 |= (1UL << 31);
  if (lamp_dot_hv31) hv5222_1 |= (1UL << 30);
  if (lamp_plus_hv32) hv5222_1 |= (1UL << 31);
  hspi->transfer32(hv5222_2);
  hspi->transfer32(hv5222_1);
  #endif

  hspi->endTransaction();
  CS_ON_HSPI;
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
