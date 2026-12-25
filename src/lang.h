#ifdef IV_13
const char* DEVICE_NAME[] = {"<a href='https://github.com/ch32v003j4m6/in14_in18_nixie_clock_esp32' style='text-decoration:none;color:inherit'>Часы на IV-13</a>", "<a href='https://github.com/ch32v003j4m6/in14_in18_nixie_clock_esp32' style='text-decoration:none;color:inherit'>IV-13 clock</a>"};
#elif defined(IV_20)
const char* DEVICE_NAME[] = {"<a href='https://github.com/ch32v003j4m6/in14_in18_nixie_clock_esp32' style='text-decoration:none;color:inherit'>Часы на IV-20</a>", "<a href='https://github.com/ch32v003j4m6/in14_in18_nixie_clock_esp32' style='text-decoration:none;color:inherit'>IV-20 clock</a>"};
#else
const char* DEVICE_NAME[] = {"<a href='https://github.com/ch32v003j4m6/in14_in18_nixie_clock_esp32' style='text-decoration:none;color:inherit'>Часы на IN-14/IN-18</a>", "<a href='https://github.com/ch32v003j4m6/in14_in18_nixie_clock_esp32' style='text-decoration:none;color:inherit'>IN-14/IN-18 Nixie clock</a>"};
#endif
const char* TAB_LINKS_NAMES[] = {"Главная,Настройки,Инфо,Прошивка,Лог", "Home,Setting,Info,Firmware,Log"};
const char* REPART_NOTE[] = {"Перейти на таблицу min_spiffs: прошивка до 1.9 МБ, LittleFS 128 КБ. Настройки сохранятся. Во время записи (доли секунды) нельзя отключать питание — иначе часы восстановятся только по USB.",
                               "Switch to min_spiffs: firmware up to 1.9 MB, LittleFS 128 KB. Settings are kept. Do not cut power during the write (a fraction of a second) or the clock can only be recovered over USB."};
const char* REPART_BTN[] = {"Перейти на min_spiffs", "Switch to min_spiffs"};
const char* REPART_CONFIRM[] = {"Подтвердить: переразметить и перезагрузить", "Confirm: repartition and restart"};
const char* LOG_TITLE[] = {"Журнал событий", "Event log"};
const char* LOG_VERBOSE[] = {"Подробно (анимации, режимы):", "Verbose (animations, modes):"};
const char* LOG_CLEAR[] = {"Очистить", "Clear"};
const char* LOG_EMPTY[] = {"Записей нет", "No entries"};
const char* PAGE_TITLE[] = {"Газоразрядные часы", "Nixie tube clock"};
const char* SETTING_LANGUAGE[] = {"Язык", "Language"};
const char* SETTING_LANGUAGE_ARRAY = "  RU  ,  EN  ";
const char* SETTING_NETWORK_CONNECTION[] = {"Подключение к сети", "Network connection"};
const char* SETTING_NETWORK_SCAN_BTN[] = {"Скан", "Scan"};
const char* SETTING_NETWORK_WIFI_NAME[] = {"Имя сети:", "WiFi name:"};
const char* SETTING_NETWORK_WIFI_PASSWORD[] = {"Пароль:", "Password:"};
const char* SETTING_WIFI_CONNECT_BTN[] = {"Подключить", "Connect"};
const char* SETTING_WIFI_FORGET_BTN[] = {"Забыть WiFi", "Forget WiFi"};
const char* SETTING_WIFI_PICK[] = {"Из найденных:", "From scan:"};
const char* SETTING_WIFI_MAIN[] = {"Основная сеть", "Main network"};
const char* SETTING_WIFI_BACKUP[] = {"Резервная сеть", "Backup network"};
const char* SETTING_WIFI_BACKUP_NOTE[] = {"Если основная сеть недоступна, часы подключаются к резервной (и наоборот).",
                                          "If the main network is unavailable, the clock connects to the backup one (and vice versa)."};
const char* SETTING_WIFI_PRIO[] = {"Подключаться сначала к:", "Connect first to:"};
const char* SETTING_WIFI_PRIO_LIST[] = {"основной сети,резервной сети", "main network,backup network"};
const char* SETTING_TIME_NAME[] = {"Настройка времени", "Time setting"};
const char* SETTING_NTP_NAME[] = {"Сервер NTP:", "Server NTP:"};
const char* SETTING_TIMEZONE_NAME[] = {"Часовой пояс:", "Time zone:"};
// часовые пояса: порядок — как TZ_POSIX в clock_logic.h, затем UTC-12..UTC+12
const char* TZ_NAMES[] = {"Калининград (UTC+2),Москва / Минск (UTC+3),Самара (UTC+4),Екатеринбург (UTC+5),Омск (UTC+6),Новосибирск / Красноярск (UTC+7),Иркутск (UTC+8),Якутск (UTC+9),Владивосток (UTC+10),Магадан (UTC+11),Камчатка (UTC+12),UTC-12,UTC-11,UTC-10,UTC-9,UTC-8,UTC-7,UTC-6,UTC-5,UTC-4,UTC-3,UTC-2,UTC-1,UTC+0,UTC+1,UTC+2,UTC+3,UTC+4,UTC+5,UTC+6,UTC+7,UTC+8,UTC+9,UTC+10,UTC+11,UTC+12",
                          "Kaliningrad (UTC+2),Moscow / Minsk (UTC+3),Samara (UTC+4),Yekaterinburg (UTC+5),Omsk (UTC+6),Novosibirsk / Krasnoyarsk (UTC+7),Irkutsk (UTC+8),Yakutsk (UTC+9),Vladivostok (UTC+10),Magadan (UTC+11),Kamchatka (UTC+12),UTC-12,UTC-11,UTC-10,UTC-9,UTC-8,UTC-7,UTC-6,UTC-5,UTC-4,UTC-3,UTC-2,UTC-1,UTC+0,UTC+1,UTC+2,UTC+3,UTC+4,UTC+5,UTC+6,UTC+7,UTC+8,UTC+9,UTC+10,UTC+11,UTC+12"};
const char* SETTING_NTP_SYNC_BTN[] = {"Синхронизовать", "Synchronize"};
const char* SETTING_NTP_PERIODIC[] {"Периодическая синхронизация", "Periodic sync"};
const char* SETTING_NTP_PERIODIC_LABEL[] {"Интервал (мин)", "Interval (min)"};const char* SETTING_OP_NAME[] = {"OpenWeatherMap.org", "OpenWeatherMap.org"};
const char* SETTING_OP_APIKEY[] = {"Api ключ:", "Api Key:"};
const char* SETTING_ANIM_BY_MODE[] = {"По режиму дисплея", "By display mode"};
const char* SETTING_ANIM_TIME_MODE[] = {"Анимация время", "Time animation"};
const char* SETTING_ANIM_DATA_MODE[] = {"Анимация датчики", "Sensor animation"};
const char* SETTING_OP_CITY[] = {"Город (eng):", "City:"};
const char* SETTING_OP_SYNC_BTN[] = {"Обновить", "Update"};
const char* SETTING_NAROD_NAME[] = {"Narodmon.ru", "Narodmon.ru"};
const char* SETTING_NAROD_APIKEY[] = {"Api ключ:", "Api Key:"};
const char* SETTING_NAROD_ID[] = {"ID прибора:", "Device ID:"};
const char* SETTING_NAROD_SENSORS_LABEL[] = {"Датчики прибора", "Device sensors"};
const char* NAROD_KIND_NAMES[][5] = {{"датчик", "температура", "влажность", "давление", "сигнал"}, {"sensor", "temperature", "humidity", "pressure", "signal"}};
const char* NAROD_NOT_SET[] = {"Укажите API ключ и ID прибора", "Enter API key and device ID"};
const char* NAROD_NONE[] = {"Датчики не найдены", "No sensors found"};
const char* BRIGHT_TITLE[] = {"Яркость индикаторов", "Display brightness"};
const char* LED_TITLE[] = {"Яркость подсветки", "Backlight brightness"};
const char* BRIGHT_NO_SENSOR[] = {"Датчик освещённости не найден", "Light sensor not found"};
const char* BRIGHT_NOW[] = {"Сейчас: уровень", "Now: level"};
const char* BRIGHT_AUTO[] = {"По датчику", "By sensor"};
const char* BRIGHT_MANUAL[] = {"Ручная, %", "Manual, %"};
const char* BRIGHT_LEVELS_LABEL[] = {"Уровни: от, лк — яркость, %", "Levels: from, lx — brightness, %"};
const char* BRIGHT_ADD[] = {"+ Уровень", "+ Level"};
const char* BRIGHT_HYST[] = {"Гистерезис, %", "Hysteresis, %"};
const char* SETTING_NAROD_SENSORS[] = {",Температура,Влажность,Давление,Радиация", ",Temperature,Humidity,Pressure,Radiation"};
const char* SETTING_NAROD_SYNC_BTN[] = {"Обновить", "Update"};
const char* SETTING_RESTART_BTN[] = {"Перезагрузка", "Restart"};
const char* DATA_TYPE_SENSOR = ",t воздуха,t воды,t почвы,t точка росы,RH влажность,атм.давл.,освещенн.,Яркость,УФ-индекс,радиация,осадки,Пы,скорость,направление,концентрация,Р мощность,U напряжение,I сила тока,А энергия, % батареи,Rx, Tx трафик,логический,dBm сигнал,водосчетчик,время работы,числовой,текстовый";
const char* DISPLAY_SECONDS_SWITCH[] = {"Вкл/выкл секунды", "On/off seconds"};
const char* DISPLAY_DATA_LABEL[] = {"Данные дисплея", "Display data"};
const char* DISPLAY_DATA_SHOW_SWITCH[] = {"Автопоказ", "Auto show"};
// сервис управления (cloud.h)
const char* CLOUD_NAME[] = {"Сервис управления", "Management service"};
const char* CLOUD_ENABLE_NAME[] = {"Подключаться к сервису:", "Connect to the service:"};
const char* CLOUD_HOST_NAME[] = {"Адрес сервера:", "Server address:"};
const char* CLOUD_KEY_NAME[] = {"Ключ регистрации:", "Registration key:"};
const char* CLOUD_ID_NAME[] = {"ID часов:", "Clock ID:"};
const char* CLOUD_STATUS_NAME[] = {"Состояние:", "Status:"};
const char* CLOUD_STATE_NAMES[2][6] = {
  {"выключено", "ждёт сеть и время", "регистрация…", "подключение…", "подключено", "ошибка"},
  {"off", "waiting for network and time", "registering…", "connecting…", "connected", "error"}};
const char* CLOUD_ERR_NAMES[2][6] = {
  {"", "неверный ключ регистрации", "ID занят другими часами — удалите их в панели", "нет связи с сервером", "сервер ответил", "брокер не пустил"},
  {"", "wrong registration key", "ID is bound to another clock — delete it in the panel", "no connection to the server", "server replied", "broker refused"}};
const char* WAVE_LABEL[] = {"Анимация яркости:", "Brightness animation:"};
const char* WAVE_MODE_NAME[] = {"Режим:", "Mode:"};
const char* WAVE_MODE_ARRAY[] = {"Волна справа налево,Волна слева направо,Волна туда-обратно,Вспышка сменившихся цифр,Случайные вспышки,Случайный",
                                 "Wave right to left,Wave left to right,Wave ping-pong,Flash changed digits,Random flashes,Random"};
const char* WAVE_MIN_NAME[] = {"Яркость фона, %:", "Background brightness, %:"};
const char* WAVE_PEAK_NAME[] = {"Яркость пика, %:", "Peak brightness, %:"};
const char* WAVE_ATTACK_NAME[] = {"Разгорание, мс:", "Rise, ms:"};
const char* WAVE_DECAY_NAME[] = {"Затухание, мс:", "Decay, ms:"};
const char* WAVE_POWER_NAME[] = {"Кривая затухания (степень):", "Decay curve (power):"};
const char* WAVE_STEP_NAME[] = {"Шаг волны между лампами, мс:", "Wave step between tubes, ms:"};
const char* WAVE_SENSOR_NAME[] = {"Яркость по датчику освещённости:", "Brightness by light sensor:"};
const char* WAVE_SYNC_NAME[] = {"Цифры меняются вместе с волной:", "Digits change with the wave:"};
const char* WAVE_DEFAULTS_BTN[] = {"По умолчанию", "Defaults"};
const char* SETTING_ANIM_NAME[] = {"Эффект цифр:", "Digit effect:"};
const char* SETTING_ANIM_SEC_NAME[] = {"Смена через (сек):", "Change every (sec):"};
#if defined(IV_13) || defined(IV_20)
const char* SETTING_ANIM_ARRAY[] = {"Автоцикл,Обычный,Перебор,Кроссфейд,Затухание", "Auto cycle,None,Sequential,Crossfade,Fade out / in"};
#else
const char* SETTING_ANIM_ARRAY[] = {"Автоцикл,Обычный,Перебор,Кроссфейд,Затухание,Анимация яркости", "Auto cycle,None,Sequential,Crossfade,Fade out / in,Brightness animation"};
#endif
const char* DISPLAY_MODE_ANIM_NAME[] = {"Анимация режимов:", "Mode change animation:"};
const char* DISPLAY_MODE_ANIM_ARRAY[] = {"Случайная,Слева направо,Справа налево,К центру,От центра,Случ. лампы,Чётн->нечётн,Нечётн->чётн,Перебор цифр,Кроссфейд,-> LTR,<- RTL,Случ. перебор", "Random,Left to right,Right to left,To center,From center,Random tubes,Even then odd,Odd then even,Digit switch,Crossfade,Marquee LTR,Marquee RTL,Random digit flip"};
const char* DISPLAY_DOTS_ANIM_NAME[] = {"Анимация точек:", "Dots animation:"};
#ifdef IN_14
const char* DISPLAY_DOTS_ANIM_ARRAY[] = {"Бегущая,Мигают разделители,Разделители попеременно,Без точек,Случайная",
                                         "Running,Blinking separators,Alternating separators,No dots,Random"};
#else
const char* DISPLAY_DOTS_ANIM_ARRAY[] = {"Бегущая,Две точки,Попеременно,Случайная", "Running,Two dots,Alternate,Random"};
#endif

const char* SETTING_WEB_AUTH_NAME[] = {"Защита веб-интерфейса", "Web interface security"};
const char* SETTING_WEB_AUTH_PASSWORD[] = {"Новый пароль:", "New password:"};
const char* SETTING_WEB_AUTH_OLD_PASSWORD[] = {"Старый пароль:", "Old password:"};
const char* SETTING_WEB_AUTH_SAVE_BTN[] = {"Сменить пароль", "Change password"};
const char* WEB_LOGIN_TITLE[] = {"Вход", "Login"};
const char* WEB_LOGIN_PASSWORD[] = {"Пароль:", "Password:"};
const char* WEB_LOGIN_SHOW_PASS[] = {"Показать пароль", "Show password"};
const char* WEB_LOGIN_BUTTON[] = {"Войти", "Enter"};
const char* WEB_LOGOUT_BUTTON[] = {"Выход", "Logout"};
const char* WS2812_LABEL[] = {"Подсветка WS2812", "WS2812 Backlight"};
const char* WS2812_ENABLE[] = {"Вкл/выкл", "On/Off"};
const char* WS2812_ANIM[] = {"Анимация:", "Animation:"};
const char* WS2812_BRIGHT[] = {"Яркость:", "Brightness:"};
const char* WS2812_ANIM_ARRAY[] = {"Случайная,Радуга,Бегущая радуга,Случайные цвета,Мячик,Мячик со шлейфом,Огонь,Мерцание,Стробоскоп,Искры,Тёплый белый,Театр,Театр радуга,Бегущие огни,Цветная волна,Пульс,Мячики,Пакман,Матрица,Снежок", "Random,Rainbow,Running rainbow,Random colors,Bounce,Bounce trail,Fire,Twinkle,Strobe,Sparkle,Warm white,Theater,Theater rainbow,Running lights,Color wipe,Pulse,Bouncing balls,Pacman,Matrix,Snow sparkle"};
const char* WS2812_RANDOM_SEC[] = {"Интервал (сек):", "Interval (sec):"};
const char* VEML_LABEL[] = {"VEML7700 яркость подсветки", "VEML7700 backlight"};
const char* VEML_ENABLE[] = {"Вкл/выкл", "On/Off"};
const char* VEML_INTERVAL[] = {"Диапазон:", "Range:"};
const char* VEML_DESC[] = {"люкс от-до | ярк.", "lux min-max | bright"};
const char* VEML_NIXIE[] = {"VEML7700 яркость дисплея", "VEML7700 tube brightness"};
const char* VEML_NIXIE_DESC[] = {"люкс от-до | ярк.", "lux min-max | bright"};
const char* VEML_LUX_FROM[] = {"люкс от", "lux from"};
const char* VEML_LUX_TO[] = {"до", "to"};
const char* VEML_BRIGHT[] = {"ярк.", "bright"};
const char* ADD_SLOT_BTN[] = {"+ Добавить", "+ Add"};
const char* OFFTIME_LABEL[] = {"Отключение по времени", "Scheduled off"};
const char* OFFTIME_ENABLE[] = {"Вкл/выкл", "On/Off"};
const char* OFFTIME_START[] = {"Начало:", "Start:"};
const char* OFFTIME_END[] = {"Конец:", "End:"};
const char* BUZZER_LABEL[] = {"Зуммер", "Buzzer"};
const char* BUZZER_ENABLE[] = {"Вкл/выкл", "On/Off"};
const char* BUZZER_INTERVAL[] = {"Интервал:", "Interval:"};
const char* BUZZER_INTERVAL_OPTIONS[] = {"Каждые 5мин,Каждые 10мин,Каждые 30мин,Каждый час", "Every 5 min,Every 10 min,Every 30 min,Every hour"};
const char* BUZZER_DURATION[] = {"Длительность (мс):", "Duration (ms):"};
const char* BUZZER_VOLUME[] = {"Громкость:", "Volume:"};
const char* BUZZER_MELODY[] = {"Сигнал:", "Beep:"};
const char* BUZZER_MELODY_OPTIONS[] = {"Двойной,Тройной,Вверх,Вниз,Сирена,Короткий,Точное время,Кукушка,Вестминстер,Динь-дон,Трель,Аккорд,Капля,Электронные часы",
                                       "Double,Triple,Up,Down,Siren,Short,Time pips,Cuckoo,Westminster,Ding-dong,Trill,Chord,Drop,Digital watch"};
const char* ALARM_LABEL[] = {"Будильник", "Alarm"};
const char* ALARM_ENABLE[] = {"Вкл/выкл", "On/Off"};
const char* ALARM_TIME[] = {"Время:", "Time:"};
const char* ALARM_MELODY[] = {"Мелодия:", "Melody:"};
const char* ALARM_MELODY_OPTIONS[] = {"Перелив,Утро,Классика,Простой,Тетрис,Марио,Имперский марш,Take On Me,Nokia,Звёздные войны,Jingle Bells,Горн,Ода к радости,К Элизе,Турецкий марш,Канкан,Утро (Григ),Рассвет",
                                      "Chime,Morning,Classical,Simple,Tetris,Mario,Imperial March,Take On Me,Nokia,Star Wars,Jingle Bells,Bugle,Ode to Joy,Fur Elise,Turkish March,Can-can,Morning Mood (Grieg),Dawn"};
const char* ALARM_DURATION[] = {"Длительность (сек):", "Duration (sec):"};
const char* ALARM_VOLUME[] = {"Громкость:", "Volume:"};
const char* ALARM_TEST[] = {"Проверка:", "Test:"};
const char* ALARM_DAYS_LABEL[] = {"Дни:", "Days:"};
const char* ALARM_DAY_NAMES[2][7] = {{"Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"}, {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"}};
const char* ALARM_ADD[] = {"+ Будильник", "+ Alarm"};
const char* ALARM_NONE[] = {"Будильников нет", "No alarms"};
const char* ALARM_TEST_START[] = {"Старт", "Start"};
const char* ALARM_TEST_STOP[] = {"Стоп", "Stop"};
const char* CLEAN_LABEL[] = {"Тренировка катодов", "Cathode cleaning"};
const char* CLEAN_NOTE[] = {"Раз в сутки все цифры по очереди на полной яркости — против «отравления» редко горящих катодов", "Once a day all digits in turn at full brightness, against poisoning of rarely lit cathodes"};
const char* CLEAN_TIME[] = {"Время:", "Time:"};
const char* CLEAN_MINUTES[] = {"Длительность, мин:", "Duration, min:"};
const char* REBOOT_LABEL[] = {"Перезагрузка по расписанию", "Scheduled reboot"};
const char* REBOOT_ENABLE[] = {"Вкл/выкл", "On/Off"};
const char* REBOOT_TIME[] = {"Время:", "Time:"};
