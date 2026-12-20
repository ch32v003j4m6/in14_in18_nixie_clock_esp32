// Библиотеки, выбор модели часов (IN_14 / IN_18 / IV_13 / IV_20), имя в сети, выводы платы
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

#include <Arduino.h>
#include <esp_sntp.h>
#include "time.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <LittleFS.h>
#include <FileData.h>
#include <GyverPortal.h>
#include <MD5Builder.h>
#include <Arduino_JSON.h>
#include <stdarg.h>
#include "SPI.h"
#include "timer2Minim.h"
#include "ws2812_driver.h"
#include "Adafruit_VEML7700.h"
#include "lwip/raw.h"
#include "lwip/ip4.h"
#include "lwip/icmp.h"
#include "lwip/pbuf.h"

#define FORMAT_LITTLEFS_IF_FAILED true
#include <esp_wifi.h>

#if !defined(IN_14) && !defined(IN_18) && !defined(IV_13) && !defined(IV_20)
#define IN_14
#endif

#if (defined(IN_14) + defined(IN_18) + defined(IV_13) + defined(IV_20)) > 1
#error "Select only one display variant"
#endif

#ifdef IN_14
#define YOUR_HOSTNAME "IN14-NIXIE" // Имя устройства для отображение в списке подключенных устройств роутера
#define FW_MODEL "IN-14"
#endif

#ifdef IN_18
#define YOUR_HOSTNAME "IN18-NIXIE" // Имя устройства для отображение в списке подключенных устройств роутера
#define FW_MODEL "IN-18"
#endif

#ifdef IV_13
#define YOUR_HOSTNAME "iv13-clock" // Имя устройства для отображение в списке подключенных устройств роутера
#define FW_MODEL "IV-13"
#endif

#ifdef IV_20
#define YOUR_HOSTNAME "iv20-clock" // Имя устройства для отображение в списке подключенных устройств роутера
#define FW_MODEL "IV-20"
#endif

// версия прошивки для сервиса управления (cloud.h): дата и время сборки
#define FW_VERSION __DATE__ " " __TIME__

// Скрыть блок «Сервис управления» в веб-интерфейсе часов (адрес сервера, ключ регистрации, ID, состояние).
// Сервис при этом работает с уже сохранёнными настройками, но изменить их из веб-интерфейса часов нельзя —
// ни на странице, ни подделанным запросом. Закомментируйте, чтобы блок снова появился (например, чтобы
// подключить новые часы к серверу).
#define CLOUD_HIDE_UI

// Адрес сервера и ключ регистрации по умолчанию — из src/cloud_secrets.h (не в git, образец —
// cloud_defaults.example.h). Новые часы и часы с пустыми адресом / ключом подключаются к серверу сами
#if __has_include("cloud_secrets.h")
#include "cloud_secrets.h"
#endif

#define CS_ON (GPIO.out_w1ts = ((uint32_t)1 << 5))
#define CS_OFF (GPIO.out_w1tc = ((uint32_t)1 << 5))
#define CS_ON_HSPI (GPIO.out_w1ts = ((uint32_t)1 << 15))
#define CS_OFF_HSPI (GPIO.out_w1tc = ((uint32_t)1 << 15))

#define BL 2
#define G 16
#define LE 15
#define LEDS_COUNT 6

#ifdef IN_14
#define LEDS_PIN 4
#endif

#ifdef IN_18
#define LEDS_PIN 16
#endif

#ifdef IV_13
#define LEDS_PIN 27
#endif

#ifdef IV_20
#define LEDS_PIN 4
#endif

#define HSPI_MISO 12
#define HSPI_MOSI 13
#define HSPI_SCLK 14
#define HSPI_SS 15

#define LAMP_DOT_BIT 30
#define LAMP_PLUS_BIT 31
#define LAMP_CELSIUS_BIT 30
#define LAMP_PERCENT_BIT 31
#define num_ranges 6
