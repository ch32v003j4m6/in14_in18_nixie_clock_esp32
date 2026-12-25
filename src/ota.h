// Прошивка по сети (ArduinoOTA)
#include <esp_task_wdt.h>
// Часть сборки одним файлом: подключается из main.cpp в указанном там порядке.

void OtaUpdate()
{
  char otaHostname[30];
  sprintf_P(otaHostname, (PGM_P)F("%S"), YOUR_HOSTNAME);

  ArduinoOTA.setHostname(otaHostname);
  ArduinoOTA.setPassword(webPass);   // пароль прошивки по сети = пароль веб-интерфейса (upload_flags = --auth=...)
  ArduinoOTA.onStart([]() {
    settingsWriteNow();   // настройки пишутся с задержкой — сохранить до перезагрузки
    String type;
    if (ArduinoOTA.getCommand() == U_FLASH)
      type = "sketch";
    else
      type = "filesystem";
    Serial.println("Start updating " + type);
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("\nEnd");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("Progress: %u%%\r", total ? (unsigned)(progress * 100ULL / total) : 0);
    esp_task_wdt_reset();   // прошивка идёт внутри loop1 дольше сторожевого таймера (loop1.h)
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("Error[%u]: ", error);
    if (error == OTA_AUTH_ERROR) Serial.println("Auth Failed");
    else if (error == OTA_BEGIN_ERROR) Serial.println("Begin Failed");
    else if (error == OTA_CONNECT_ERROR) Serial.println("Connect Failed");
    else if (error == OTA_RECEIVE_ERROR) Serial.println("Receive Failed");
    else if (error == OTA_END_ERROR) Serial.println("End Failed");
  });
  ArduinoOTA.begin();
  Serial.println("Ready");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());
}
