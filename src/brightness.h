// Яркость индикаторов и подсветки: уровни по освещённости, плавный переход, предпросмотр; датчик VEML7700
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

// ---------- Яркость индикаторов: уровни по освещённости ----------

// Уровни по умолчанию: пороги прежней таблицы lux_ranges, яркость — из brigh_values варианта ламп
void setBrightDefaults()
{
  static const uint16_t lux[num_ranges] = {0, 15, 50, 100, 300, 700};
  mydata.bright_auto = 1;
  mydata.bright_manual = 100;      // без датчика — полная яркость, как было раньше
  mydata.bright_levels = num_ranges;
  mydata.bright_hyst = 10;
  memset(mydata.bright_lux, 0, sizeof(mydata.bright_lux));
  memset(mydata.bright_pct, 0, sizeof(mydata.bright_pct));
  for (byte i = 0; i < num_ranges; i++) {
    mydata.bright_lux[i] = lux[i];
    mydata.bright_pct[i] = lumOldToNew((brigh_values[i] * 100 + 127) / 255);
  }
}

// Подсветка WS2812 по умолчанию: пороги и яркость прежней таблицы диапазонов (10/30/60/100/150/200 из 255)
void setLedDefaults()
{
  static const uint16_t lux[num_ranges] = {0, 15, 50, 100, 300, 700};
  static const byte val[num_ranges] = {10, 30, 60, 100, 150, 200};
  mydata.led_manual = lumOldToNew(40);   // пороги и яркость прежней линейной таблицы — в новой шкале
  mydata.led_levels = num_ranges;
  mydata.led_hyst = 10;
  memset(mydata.led_lux, 0, sizeof(mydata.led_lux));
  memset(mydata.led_pct, 0, sizeof(mydata.led_pct));
  for (byte i = 0; i < num_ranges; i++) {
    mydata.led_lux[i] = lux[i];
    mydata.led_pct[i] = lumOldToNew((val[i] * 100 + 127) / 255);
  }
}

// Сортировка уровней по порогу (вызывается при построении страницы и загрузке).
// В action() не сортируем, чтобы индексы полей на открытой странице не разъезжались.
// cur — текущий уровень, следует за своим порогом при перестановке. Сама сортировка, выбор уровня
// и плавный переход — в clock_logic.h.
bool sortBrightLevels() { return sortLevels(mydata.bright_lux, mydata.bright_pct, mydata.bright_levels, bright_level); }
bool sortLedLevels() { return sortLevels(mydata.led_lux, mydata.led_pct, mydata.led_levels, led_level); }

portMUX_TYPE brightMux = portMUX_INITIALIZER_UNLOCKED;

// Целевая яркость индикаторов, % (без плавного перехода). anim — работает анимация яркости ламп:
// при выключенной «Яркости по датчику» анимация идёт с ручной яркостью, остальное — по датчику.
byte brightTargetPct(bool anim)
{
  bool sensor = mydata.bright_auto && veml_ok;
#if !(defined(IV_13) || defined(IV_20))
  if (anim && !mydata.anim_sensor) sensor = false;
#endif
  if (clean_active) return 100;                       // тренировка катодов — полная яркость
  if (bright_preview) return bright_preview_pct;      // предпросмотр при настройке
  if (sensor) return mydata.bright_pct[bright_level];
  return mydata.bright_manual;
}

// Записать bright_duty в аппаратный ШИМ (вызывать под brightMux)
void brightWrite()
{
#if !(defined(IV_13) || defined(IV_20))
  extern volatile uint16_t npwmHoldScale;   // nixie_driver.h: удержание на время записи во флеш
  ledcWrite(PWM_CHANNEL, nixiePwmValue(((uint32_t)bright_duty * npwmHoldScale) >> 15));
#else
  ledcWrite(PWM_CHANNEL, nixiePwmValue(bright_duty));
#endif
}

// Сразу (без плавного перехода) выставить яркость pct; возвращает прежнюю и новую (для компенсации
// программным ШИМ ламп — nixie_driver.h). false — яркость ещё не задана или уже такая.
bool brightJump(byte pct, int& from, int& to)
{
  bool ok = false;
  portENTER_CRITICAL(&brightMux);
  from = bright_duty;
  to = lum16(pct) >> 4;
  if (from > 0 && to > 0 && from != to && !offtime_active) {
    bright_duty = to;
    brightWrite();
    ok = true;
  }
  portEXIT_CRITICAL(&brightMux);
  return ok;
}

// Вызывается каждые 100 мс из loop2. Освещённость обновляет vemlTask.
void AutoBrightness()
{
  uint32_t now = millis();
  // подсветка WS2812 («По датчику» — mydata.veml_enable); саму яркость выставляет ws2812Task
  bool ledSensor = mydata.veml_enable && veml_ok;
  if (ledSensor) led_level = selectLevel(vemllux, mydata.led_lux, mydata.led_levels, led_level, mydata.led_hyst);
  if (led_preview && now - led_preview_start > 3000) led_preview = false;
  byte lp;
  if (led_preview) lp = led_preview_pct;
  else if (ledSensor) lp = mydata.led_pct[led_level];
  else lp = mydata.led_manual;
  led_target_pct = lp;
  led_bright = fadeTo(led_bright, lum16(lp));   // шкала по ощущению (clock_logic.h)

  // индикаторы
  if (offtime_active) {        // ночное отключение: ШИМ гасит loop1/loop2, после него — заново
    bright_duty = -1;
    return;
  }
  bool sensor = mydata.bright_auto && veml_ok;
  if (sensor) bright_level = selectLevel(vemllux, mydata.bright_lux, mydata.bright_levels, bright_level, mydata.bright_hyst);
  if (bright_preview && now - bright_preview_start > 3000) bright_preview = false;
#if !(defined(IV_13) || defined(IV_20))
  extern volatile bool banimWanted;   // nixie_driver.h
  byte pct = brightTargetPct(banimWanted);
#else
  byte pct = brightTargetPct(false);
#endif
  bright_target_pct = pct;
  portENTER_CRITICAL(&brightMux);   // bright_duty меняет и задача ШИМ ламп (brightJump)
  bright_duty = fadeTo(bright_duty, lum16(pct) >> 4);   // шкала по ощущению, ШИМ 12 бит (clock_logic.h)
  brightWrite();
  portEXIT_CRITICAL(&brightMux);
}

void startBrightPreview(byte pct)
{
  bright_preview = true;
  bright_preview_start = millis();
  bright_preview_pct = pct;
}

void startLedPreview(byte pct)
{
  led_preview = true;
  led_preview_start = millis();
  led_preview_pct = pct;
}

bool vemlInit(bool log_result) {
  Wire.begin();          // без этого первая проверка шины при загрузке не проходит, датчик находился только через ~60 с
  Wire.setTimeOut(50);
  Wire.beginTransmission(VEML7700_I2CADDR_DEFAULT);
  if (Wire.endTransmission() != 0) {
    veml_ok = false;
    if (log_result) log_add('W', "VEML7700 not found, lux disabled");
    return false;
  }
  if (!veml_initialized) {
    veml_ok = veml.begin();
    veml_initialized = veml_ok;
  } else {
    veml_ok = true;
  }
  if (veml_ok) {
    veml.setLowThreshold(10000);
    veml.setHighThreshold(20000);
    veml.interruptEnable(true);
    if (log_result) log_add('I', "VEML7700 init OK");
  } else if (log_result) {
    log_add('W', "VEML7700 not found, lux disabled");
  }
  return veml_ok;
}

bool vemlRecover(bool log_result) {
  Wire.end();
  delay(10);
  Wire.begin();
  delay(10);
  return vemlInit(log_result);
}
