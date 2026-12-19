// Прошивка часов на газоразрядных индикаторах IN-14 / IN-18 и ВЛИ IV-13 / IV-20 (ESP32).
// Сборка одним файлом: все части подключаются здесь, порядок важен — каждая часть использует только то,
// что подключено выше. Модель часов задаётся флагом сборки (см. platformio.ini).

// данные и состояние
#include <hw_config.h>
#include <settings_data.h>
#include <event_log.h>
#include <clock_logic.h>
#include <melodies.h>
#include <globals.h>

// время, сеть, яркость, индикаторы
#include <ntp_time.h>
#include <wifi_conn.h>
#include <ota.h>
#include <brightness.h>
#include <hw_timers.h>
#include <nixie_driver.h>
#include <display.h>

// задачи FreeRTOS и звук
#include <ws2812.h>
#include <tasks.h>
#include <sound.h>
#include <loop2.h>

// интернет-сервисы и веб-интерфейс
#include <net_services.h>
#include <web_helpers.h>
#include <cloud.h>
#include <web_server.h>
#include <web_info.h>
#include <web_pages.h>
#include <web_actions.h>

// эффекты смены цифр, основной цикл и запуск
#include <effects.h>
#include <cathode_clean.h>
#include <loop1.h>
#include <settings_migrate.h>
#include <setup.h>
