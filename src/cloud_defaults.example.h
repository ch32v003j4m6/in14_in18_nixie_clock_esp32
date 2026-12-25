// Образец настроек сервиса управления по умолчанию. Скопируйте в cloud_secrets.h (он в .gitignore)
// и впишите свои значения: новые часы и часы со стёртыми настройками подключатся к серверу сами.
// Ключ регистрации — REGISTRATION_KEY в .env сервера (server/README.md).
#define CLOUD_DEFAULT_HOST "clocks.example.com"
#define CLOUD_DEFAULT_KEY ""
// Пароль своей точки доступа часов (включается, если сети нет 5 минут или она не задана), WPA2,
// не меньше 8 символов. Без него точка доступа открытая.
// #define WIFI_AP_PASSWORD "change-me-123"
