// Аппаратные таймеры и их прерывания
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

/*
void IRAM_ATTR brightness_timer()
{
  timer0=true;
}
*/
void IRAM_ATTR second_timer()
{
  portENTER_CRITICAL_ISR(&secondTimerMux);
  second_ticks++;
  portEXIT_CRITICAL_ISR(&secondTimerMux);
}

void IRAM_ATTR ws2812_timer_isr()
{
  ws2812_hw_ticks++;
  if (ws2812TaskHandle != NULL) {
    BaseType_t higherPriorityTaskWoken = pdFALSE;
    vTaskNotifyGiveFromISR(ws2812TaskHandle, &higherPriorityTaskWoken);
    if (higherPriorityTaskWoken) portYIELD_FROM_ISR();
  }
}

void IRAM_ATTR veml_timer_isr()
{
  if (vemlTaskHandle != NULL) {
    BaseType_t higherPriorityTaskWoken = pdFALSE;
    vTaskNotifyGiveFromISR(vemlTaskHandle, &higherPriorityTaskWoken);
    if (higherPriorityTaskWoken) portYIELD_FROM_ISR();
  }
}

void init_timers(){
  /*
  Timer0_Cfg = timerBegin(0, 80, true);
  timerAttachInterrupt(Timer0_Cfg, &brightness_timer, true);
  timerAlarmWrite(Timer0_Cfg, 2000000, true);
  timerAlarmEnable(Timer0_Cfg);
*/
  Timer1_Cfg = timerBegin(1, 80, true);
  timerAttachInterrupt(Timer1_Cfg, &second_timer, true);
  timerAlarmWrite(Timer1_Cfg, 1000000, true);
  timerAlarmEnable(Timer1_Cfg);

  ws2812Timer = timerBegin(2, 80, true);
  timerAttachInterrupt(ws2812Timer, &ws2812_timer_isr, true);
  timerAlarmWrite(ws2812Timer, 30000, true);
  timerAlarmEnable(ws2812Timer);

  vemlTimer = timerBegin(3, 80, true);
  timerAttachInterrupt(vemlTimer, &veml_timer_isr, true);
  timerAlarmWrite(vemlTimer, 1000000, true);   // опрос VEML7700 раз в секунду
  timerAlarmEnable(vemlTimer);
}
