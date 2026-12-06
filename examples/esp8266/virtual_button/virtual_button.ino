/**
 * @file virtual_button.ino
 * @author Vladimir Shatalov (valesh-soft@yandex.ru)
 *
 * @brief Пример создания модуля WiFi-выключателя на esp8266;
 *
 *        В примере используется виртуальная кнопка, т.е. callback-функция,
 *        которая будет вызываться вместо отправки команды удаленному реле.
 *
 * @version 1.6
 * @date 04.12.2026
 *
 * @copyright Copyright (c) 2023-2026
 *
 */
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WiFiUdp.h>
#include <FS.h>
#include <shSRControl.h>

#define BUTTON_1_PIN D5 // пин для подключения локальной кнопки

#define FILESYSTEM LittleFS

const char *const ssid = "**********"; // имя (SSID) вашей Wi-Fi сети
const char *const pass = "**********"; // пароль для подключения к вашей Wi-Fi сети

const uint16_t LOCAL_PORT = 54321; // локальный порт для прослушивания udp-пакетов

ESP8266WebServer HTTP(80);
WiFiUDP udp;

#if FILESYSTEM == LittleFS
#include <LittleFS.h>
#endif

const int8_t LED_PIN = LED_BUILTIN;

shSwitchControl switch_control;

String tasks_page = "/tasks_page"; // адрес страницы планировщика задач

// callback-функция, которая будет вызываться при срабатывании виртуальной кнопки:
// с помощью переключателя в Web-интерфейсе, с помощью клика локальной кнопкой
// с помощью планировщика задач или с помощью Wi-Fi-выключателя
// вы можете добавить в эту функцию все, что вам нужно
void button_callback()
{
  Serial.println();
  Serial.println("The virtual button has been clicked.");
  Serial.println();
}

void setup()
{
  Serial.begin(115200);
  Serial.println();

  // работаем с одним реле
  switch_control.init(1);

  // следующая настройка может быть заменена сохраненной в файле конфигурации,
  // поэтому устанавливается здесь - на случай, если это первый запуск, и файла
  // конфигурации еще нету
  switch_control.setUdpPort(LOCAL_PORT);

  // добавляем виртуальную кнопку
  switch_control.addVirtualButton("v_button", button_callback, BUTTON_1_PIN);

  // подключаем Web-интерфейс
  if (FILESYSTEM.begin())
  {
    switch_control.attachWebInterface(&HTTP, &FILESYSTEM, tasks_page);
  }

  // устанавливаем WiFi-подключение
  pinMode(LED_PIN, OUTPUT);
  Serial.print(F("Connecting to "));
  Serial.println(ssid);
  WiFi.begin(ssid, pass);

  while (WiFi.status() != WL_CONNECTED)
  {
    digitalWrite(LED_PIN, !digitalRead(LED_PIN));
    delay(100);
    Serial.print('.');
  }
  digitalWrite(LED_PIN, HIGH);
  Serial.println();

  Serial.println(F("WiFi connected"));
  Serial.print(F("IP address: "));
  Serial.println(WiFi.localIP());
  Serial.print("Subnet mask: ");
  Serial.println(WiFi.subnetMask());

  // запускаем модуль для работы с UDP-пакетами
  // если вы не собираетесь использовать WiFi-выключатели и планируете
  // управлять модулем только через Web-интерфейс, то можете пропустить
  // этот шаг
  if (switch_control.startUdpInteraction(&udp))
  {
    Serial.println(F("Device started"));
  }
  else
  {
    Serial.println(F("failed, restart"));
    ESP.restart();
  }

  // запускаем HTTP-сервер для работы Web-интерфейса
  HTTP.onNotFound([]()
                  { HTTP.send(404, "text/plan", F("404. File not found.")); });
  HTTP.begin();
}

void loop()
{
  switch_control.tick();
}
