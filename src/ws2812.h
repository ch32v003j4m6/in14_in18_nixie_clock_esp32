// Подсветка WS2812: эффекты и задача ws2812Task
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

static byte hue = 0;
static int idex = 0;
static int bouncedirection = 0;
static int phase = 0;
static byte fire_heat[LEDS_COUNT];
static int ball_pos[3];
static int ball_speed[3];
static byte ball_init = 0;
static uint32_t ws2812_last_random_tick = 0;
static byte ws2812_rand_anim = 1;

void ws2812_effect() {
  bool ws2812_enable = mydata.ws2812_enable;
  bool ap_mode = mydata.ap_mode;
  uint8_t ws2812_anim = mydata.ws2812_anim;
  uint8_t anim_by_mode = mydata.anim_by_mode;
  uint8_t anim_time_mode = mydata.anim_time_mode;
  uint8_t anim_data_mode = mydata.anim_data_mode;
  uint8_t autoshow_min = mydata.autoshow_min;
  uint8_t autoshow_select_sec[7];
  memcpy(autoshow_select_sec, mydata.autoshow_select_sec, sizeof(mydata.autoshow_select_sec));
  int display = ::display;
  int displayState = ::displayState;

  if (!ws2812_enable && !ap_mode) {
    ws2812_set_brightness(0);
    fill_solid(leds, LEDS_COUNT, CRGB::Black);
  ws2812_show(leds, LEDS_COUNT, LEDS_PIN);
  if (ap_mode) hue = 0;
    return;
  }

  // яркость по уровням освещённости (или ручная) считает AutoBrightness() в loop2, с плавным переходом
  int lb = led_bright;
  ws2812_set_brightness(lb < 0 ? ledLum16(mydata.led_manual) : (uint16_t)lb);

  byte anim = ws2812_anim;
  if (anim_by_mode) {
    if (displayState == MODE_TIME) anim = anim_time_mode;
    else anim = anim_data_mode;
  }
  if (anim == 0) {
    byte interval = max((byte)1, mydata.ws2812_random_sec);   // «интервал случайной смены», с
    static byte prev_display = 0;
    uint32_t ticks = ws2812_hw_ticks;
    if (display != prev_display) {
      ws2812_last_random_tick = ticks;
      byte next;
      do { next = random(1, 20); } while (next == ws2812_rand_anim);
      ws2812_rand_anim = next;
      prev_display = display;
    }
    if (ticks - ws2812_last_random_tick >= (uint32_t)interval * 33UL) {
      ws2812_last_random_tick = ticks;
      byte next;
      do { next = random(1, 20); } while (next == ws2812_rand_anim);
      ws2812_rand_anim = next;
    }
    anim = ws2812_rand_anim;
  }

  if (ap_mode) {
    hue = 0;
    anim = 15;
  }

  if (idex < 0 || idex >= LEDS_COUNT) idex = 0;

  switch (anim) {
    case 1: // Rainbow fade
      fill_rainbow(leds, LEDS_COUNT, hue, 7);
      hue++;
      break;

    case 2: // Running rainbow
      leds[idex] = CRGB(CHSV(hue, 255, 255));
      fadeToBlackBy(leds, LEDS_COUNT, 20);
      idex = (idex + 1) % LEDS_COUNT;
      hue += 4;
      break;

    case 3: // Random colors
      if (phase % 30 == 0)
        for (int i = 0; i < LEDS_COUNT; i++)
          leds[i] = CHSV(random(256), 255, 255);
      phase++;
      break;

    case 4: // Color bounce
      fadeToBlackBy(leds, LEDS_COUNT, 40);
      leds[idex] = CRGB(CHSV(hue, 255, 255));
      if (bouncedirection == 0) { idex++; if (idex >= LEDS_COUNT) { bouncedirection = 1; idex--; } }
      else { idex--; if (idex < 0) { bouncedirection = 0; idex++; } }
      hue += 2;
      break;

    case 5: { // Color bounce fade
      fadeToBlackBy(leds, LEDS_COUNT, 60);
      leds[idex] = CRGB(CHSV(hue, 255, 255));
      int iL1 = (idex + 1) % LEDS_COUNT;
      int iL2 = (idex + 2) % LEDS_COUNT;
      int iR1 = (idex - 1 + LEDS_COUNT) % LEDS_COUNT;
      int iR2 = (idex - 2 + LEDS_COUNT) % LEDS_COUNT;
      leds[iL1] = CRGB(CHSV(hue, 255, 150));
      leds[iR1] = CRGB(CHSV(hue, 255, 150));
      leds[iL2] = CRGB(CHSV(hue, 255, 60));
      leds[iR2] = CRGB(CHSV(hue, 255, 60));
      if (bouncedirection == 0) { idex++; if (idex >= LEDS_COUNT) { bouncedirection = 1; idex--; } }
      else { idex--; if (idex < 0) { bouncedirection = 0; idex++; } }
      hue += 2;
      break;
    }

    case 6: { // Fire
      for (int i = LEDS_COUNT - 1; i > 0; i--)
        fire_heat[i] = (fire_heat[i - 1] + fire_heat[i]) / 2;
      fire_heat[0] = random8(255);
      for (int i = 0; i < LEDS_COUNT; i++)
        leds[i] = HeatColor(fire_heat[i]);
      break;
    }

    case 7: // Twinkle
      for (int i = 0; i < LEDS_COUNT; i++) {
        if (random8() < 20) leds[i] = CHSV(random(256), 255, 255);
        else leds[i].nscale8(230);
      }
      break;

    case 8: // Strobe
      fill_solid(leds, LEDS_COUNT, (phase % 8 == 0) ? CRGB(CHSV(hue, 255, 255)) : CRGB::Black);
      hue += 8;
      phase++;
      break;

    case 9: // Sparkle
      for (int i = 0; i < LEDS_COUNT; i++) {
        if (random8() < 5) leds[i] = CRGB::White;
        else leds[i].nscale8(220);
      }
      break;

    case 10: // Static warm white
      fill_solid(leds, LEDS_COUNT, CRGB(255, 160, 60));
      break;

    case 11: // Theater chase
      for (int i = 0; i < LEDS_COUNT; i++)
        leds[i] = ((i + phase / 4) % 3 == 0) ? CRGB(CHSV(hue, 255, 255)) : CRGB::Black;
      phase++;
      hue++;
      break;

    case 12: // Theater chase rainbow
      for (int i = 0; i < LEDS_COUNT; i++)
        leds[i] = ((i + phase / 4) % 3 == 0) ? CRGB(CHSV(hue + i * 30, 255, 255)) : CRGB::Black;
      phase++;
      hue++;
      break;

    case 13: // Running lights
      for (int i = 0; i < LEDS_COUNT; i++) {
        int p = (i + phase / 2) * 64 / LEDS_COUNT;
        leds[i] = CHSV(hue, 255, sin8(p));
      }
      hue++;
      phase++;
      break;

    case 14: // Color wipe
      leds[(phase / 4) % LEDS_COUNT] = CRGB(CHSV(hue, 255, 255));
      if (phase % 4 == 0)
        if ((phase / 4) % LEDS_COUNT == 0) hue += 8;
      phase++;
      break;

    case 15: { // Pulse one color
  static uint8_t hp = 0;
  uint8_t b;
  if (hp < 8) b = sin8(hp * 32);
  else if (hp < 12) b = 0;
  else if (hp < 22) b = sin8((hp - 12) * 18);
  else if (hp < 40) b = 0;
  else b = 0, hp = 0;
  hp++;
  uint8_t cp = LEDS_COUNT / 2;
  for (int i = 0; i < LEDS_COUNT; i++) {
    uint8_t dist = abs(i - cp);
    uint8_t br = (b > dist * 40) ? b - dist * 40 : 0;
    leds[i] = CHSV(hue, 255, br);
  }
  if (hp % 8 == 0) hue++;
break;
    }

    case 16: { // Bouncing balls
      if (!ball_init) { ball_init = 1; for (int i = 0; i < 3; i++) { ball_pos[i] = i * 85; ball_speed[i] = 4 + i * 2; } }
      for (int i = 0; i < 3; i++) {
        ball_pos[i] += ball_speed[i];
        if (ball_pos[i] >= (LEDS_COUNT - 1) * 255) { ball_speed[i] = -ball_speed[i]; ball_pos[i] = (LEDS_COUNT - 1) * 255; }
        if (ball_pos[i] < 0) { ball_speed[i] = -ball_speed[i]; ball_pos[i] = 0; }
      }
      fadeToBlackBy(leds, LEDS_COUNT, 40);
      for (int i = 0; i < 3; i++) {
        byte idx = ball_pos[i] / 255;
        byte bright = ball_pos[i] % 255;
        leds[idx] += CHSV(i * 85, 255, bright);
      }
      break;
    }

    case 17: { // Pacman
      byte pos = (phase / 4) % (LEDS_COUNT + 3);
      byte on = (phase / 4) % (LEDS_COUNT * 2) < LEDS_COUNT;
      fadeToBlackBy(leds, LEDS_COUNT, 20);
      for (int i = 0; i < LEDS_COUNT; i++)
        if (i == pos && on) leds[i] = CRGB(CHSV(32, 255, 255));
      phase++;
      break;
    }

    case 18: // Matrix rain
      for (int i = 0; i < LEDS_COUNT; i++) {
        if (random8() < 10) leds[i] = CRGB::Green;
        else if (random8() < 30) leds[i] = CRGB(0, 50, 0);
        else leds[i].nscale8(200);
      }
      break;

case 19: // Snow sparkle - falling snow
{
  static uint8_t snow_mask = 0;
  static uint8_t snow_step = 0;
  snow_step++;
  if (snow_step >= 5) {
    snow_step = 0;
    snow_mask = (snow_mask << 1) & 0x3F;
    if (random(100) < 25) snow_mask |= 1;
  }
  fill_solid(leds, LEDS_COUNT, CHSV(160, 50, 80));
  for (int i = 0; i < LEDS_COUNT; i++)
    if (snow_mask & (1 << i)) leds[i] = CRGB::White;
  break;
}
  default: break;
  }
  ws2812_show(leds, LEDS_COUNT, LEDS_PIN);
}
void ws2812Task(void* pvParameters) {
  while (1) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (offtime_active) {
      ws2812_set_brightness(0);
      fill_solid(leds, LEDS_COUNT, CRGB::Black);
      ws2812_show(leds, LEDS_COUNT, LEDS_PIN);
    } else {
      ws2812_effect();
    }
  }
}
