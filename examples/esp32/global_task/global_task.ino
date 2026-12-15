/**
 * @file global_task.ino
 * @author Vladimir Shatalov (valesh-soft@yandex.ru)
 *
 * @brief Пример создания модуля WiFi-реле (розетка, люстра и т.д.) на esp32;
 *
 *        В примере показано применение глобальной задачи. Глобальная задача
 *        в примере запускается и останавливается с помощью виртуального реле.
 *        Если задача не была остановлена, она сама завершает выполнение после
 *        после 300 срабатываний, т.е. через 5 минут.
 *
 *        Глобальная задача может использоваться как в модуле WiFi-реле, так
 *        и в модуле WiFi-выключателя.
 *
 * @version 1.6
 * @date 04.12.2026
 *
 * @copyright Copyright (c) 2023-2026
 *
 */
#include <WiFi.h>
#include <WiFiUdp.h>
#include <shSRControl.h>

#define BUTTON_1_PIN 17 // пин для подключения локальной кнопки

#define FILESYSTEM FFat
// Вам нужно отформатировать файловую систему только один раз
// после первого запуска нужно изменить эту настройку на false
// и перепрошить модуль еще раз
#define FORMAT_FILESYSTEM false

const char *const ssid = "**********"; // имя (SSID) вашей Wi-Fi сети
const char *const pass = "**********"; // пароль для подключения к вашей Wi-Fi сети

const uint16_t LOCAL_PORT = 54321; // локальный порт для прослушивания udp-пакетов

WebServer HTTP(80);
WiFiUDP udp;

#if FILESYSTEM == FFat
#include <FFat.h>
#elif FILESYSTEM == SPIFFS
#include <SPIFFS.h>
#endif

const int8_t LED_PIN = 4;

shRelayControl relay_control;

static uint16_t counter_for_global_task = 0;

// глобальная задача; вы можете добавить в эту функцию все, что вам нужно
void global_task()
{
  counter_for_global_task++;

  Serial.println("The global task was completed " + String(counter_for_global_task) + " times.");

  // останавливаем задачу после пяти минут (300 срабатываний)
  if (counter_for_global_task >= 300)
  {
    relay_control.stopGlobalTask();
    counter_for_global_task = 0;
    Serial.println("The global task was stopped due to a timeout");
  }
}

// callback-функция, которая будет вызываться при срабатывании виртуального реле:
// с помощью переключателя в Web-интерфейсе, с помощью клика локальной кнопкой
// или с помощью Wi-Fi-выключателя
// в данном случае она управляет глобальной задачей
void virtual_relay_callback()
{
  if (!relay_control.getGlobalTaskState())
  {
    Serial.println("The global task was launched from outside.");
    relay_control.startGlobalTask();
  }
  else
  {
    Serial.println("The global task was stopped from outside.");
    relay_control.stopGlobalTask();
    counter_for_global_task = 0;
  }
}

void setup()
{
  Serial.begin(115200);
  Serial.println();

  // работаем с одним реле
  relay_control.init(1);

  // добавляем виртуальное реле, локальная кнопка подключена к пину 17
  relay_control.addVirtualRelay("relay1", virtual_relay_callback, BUTTON_1_PIN);
  // добавляем глобальную задачу; задача будет выполняться один раз в секунду
  relay_control.addGlobalTask(1000ul, global_task, false);

  // следующая настройка может быть заменена сохраненной в файле конфигурации,
  // поэтому устанавливается здесь - на случай, если это первый запуск, и файла
  // конфигурации еще нету
  relay_control.setUdpPort(LOCAL_PORT);

  // не забудьте, форматировать файловую систему нужно только при первом запуске
  if (FORMAT_FILESYSTEM)
  {
    FILESYSTEM.format();
  }

  // подключаем Web-интерфейс и загружаем настройки
  if (FILESYSTEM.begin())
  {
    relay_control.attachWebInterface(&HTTP, &FILESYSTEM);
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
  if (relay_control.startUdpInteraction(&udp))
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
  relay_control.tick();
}
