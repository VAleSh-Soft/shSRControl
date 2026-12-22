#pragma once

#include <Arduino.h>
#include <new>
#if defined(ARDUINO_ARCH_ESP8266)
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <sntp.h>
#include <user_interface.h>
#elif defined(ARDUINO_ARCH_ESP32)
#include <WiFi.h>
#include <WebServer.h>
#include <lwip/apps/sntp.h>
#else
#error "The library is designed for use in the ESP8266 or ESP32 environment."
#endif
#include <WiFiUdp.h>
#include <FS.h>
#include <time.h>
#include <ArduinoJson.h>
#include "extras/c_page.h"
#include "extras/i_page.h"
#include "extras/t_page.h"
#include "srButtons.h"
#include "shBuzzer.h"
#include "_wdt.h"

// ===================================================

#ifdef SH_LOG_OFF
#define SRC_PRINT(x)
#define SRC_PRINTLN(x)
#define PRINT_LOCAL_RELAY_STATE(x, y)
#else
#define SRC_PRINT(x)     \
  {                      \
    if (serial && logOn) \
    {                    \
      serial->print(x);  \
    }                    \
  }
#define SRC_PRINTLN(x)    \
  {                       \
    if (serial && logOn)  \
    {                     \
      serial->println(x); \
    }                     \
  }
#define PRINT_LOCAL_RELAY_STATE(x, y)            \
  {                                              \
    if (serial && logOn)                         \
    {                                            \
      if (relayArray[x].relayName != "")         \
      {                                          \
        Serial.print(relayArray[x].relayName);   \
      }                                          \
      else                                       \
      {                                          \
        Serial.print(F("no name relay index ")); \
        Serial.print(x);                         \
      }                                          \
      Serial.print(F(": state - "));             \
      Serial.println(y);                         \
    }                                            \
  }
#endif

// ==== типы данных ==================================

#if defined(ARDUINO_ARCH_ESP32)
typedef WebServer shWebServer;
#else
typedef ESP8266WebServer shWebServer;
#endif
typedef void (*srRelayCallback)(void); // тип - указатель для Callback-функции виртуального реле
typedef void (*srGTCallback)(void);    // тип - указатель для Callback-функции глобальной задачи

// ==== настройки ====================================

#define SR_DEFAULT_UDP_PORT 54321           // номер порта по умолчанию для обмена udp-пакетами
#define SR_DEFAULT_CHECK_INTERVAL 60000ul   // интервал опроса удаленных реле модулем выключателя, миллисекунд
#define SR_SIZE_LIST_OF_REMOTE_RELAYS 10    // максимальный размер списка доступных в сети удаленных реле
#define SR_UDP_WATCHDOG_RETRY_PAUSE 30000ul // минимальный пауза между срабатываниями UdpWatchdog, милисекунд
#define SR_RELAY_FAILURE_COUNTER 3          // счетчик попыток отправки команды удаленному реле, после
                                            // которого реле считается потерянным

inline const time_t SR_MIN_VALID_TIME = 1793480400; // нижняя граница времени в формате unix-time для
                                                    // проверки, установлено ли время модуля (нужно для
                                                    // работы планировщика задач);
                                                    // время модуля считается установленным, если оно
                                                    // больше нижней границы (01.11.2026 00:00 MSK);
                                                    // если часы не синхронизированы, time() вернет время
                                                    // с момента включения модуля, т.е. заведомо меньше
                                                    // этой границы

// ==== данные планировщика задач ====================

// описание флагов периодичности выполнения задачи
enum shTaskRepeat : uint8_t
{
  TR_ONCE = 0x00,    // однократное срабатывание; 0b00000000
  TR_MON_DAY = 0x01, // по понедельникам;         0b00000001
  TR_TUE_DAY = 0x02, // по вторникам;             0b00000010
  TR_WED_DAY = 0x04, // по средам;                0b00000100
  TR_THU_DAY = 0x08, // по четвергам;             0b00001000
  TR_FRI_DAY = 0x10, // по пятницам;              0b00010000
  TR_SAT_DAY = 0x20, // по субботам;              0b00100000
  TR_SUN_DAY = 0x40, // по воскресеньям;          0b01000000
  TR_DAILY = 0x80    // ежедневное срабатывание;  0b10000000
};

// описание свойств задач планировщика
struct shSchedulerData
{
  bool task_status;         // статус задачи
  int32_t time_for_task;    // время срабатывания задачи, минут с начала суток
  uint8_t relay_index;      // индекс реле задачи
  bool action_for_relay;    // действие с реле (включить/выключить)
  shTaskRepeat task_repeat; // периодичность выполнения задачи

  shSchedulerData()
      : task_status(true),
        time_for_task(0),
        relay_index(0),
        action_for_relay(true),
        task_repeat(TR_ONCE) {}

  shSchedulerData(bool task_status,
                  int32_t time_for_task,
                  uint8_t relay_index,
                  bool action_for_relay,
                  shTaskRepeat task_repeat)
      : task_status(task_status),
        time_for_task(time_for_task),
        relay_index(relay_index),
        action_for_relay(action_for_relay),
        task_repeat(task_repeat) {}
};

// ==== данные реле/выключателей =====================

// описание типов модулей
enum srModuleType : uint8_t
{
  mtRelay,
  mtSwitch,
  mtTasks,
  mtNtp
};

// описание свойств реле
struct shRelayData
{
  String relayName;              // имя реле
  int8_t relayPin;               // пин, к которому подключено реле
  uint8_t relayControlLevel;     // управляющий уровень реле (LOW или HIGH)
  bool relayLastState;           // последнее состояние реле
  String relayDescription;       // описание реле
  srButton *relayButton;         // указатель на локальную кнопку, привязанную к реле
  srRelayCallback relayCallback; // указатель на Callback-функцию, которая будет вызываться вместо переключения реле

  shRelayData()
      : relayName(""),
        relayPin(-1),
        relayControlLevel(HIGH),
        relayDescription(""),
        relayLastState(false),
        relayButton(NULL),
        relayCallback(nullptr) {}

  shRelayData(const String &relay_name,
              uint8_t relay_pin,
              uint8_t control_level,
              int8_t relay_button_pin = -1,
              const String &relay_description = "")
      : relayName(relay_name),
        relayPin(relay_pin),
        relayControlLevel(control_level),
        relayDescription(relay_description),
        relayLastState(false),
        relayButton((relay_button_pin < 0)
                        ? NULL
                        : new (std::nothrow) srButton(relay_button_pin)),
        relayCallback(nullptr) {}

  shRelayData(const String &relay_name,
              srRelayCallback relay_callback,
              int8_t relay_button_pin = -1,
              const String &relay_descripton = "")
      : relayName(relay_name),
        relayPin(-1),

        relayControlLevel(LOW),
        relayDescription(relay_descripton),
        relayLastState(false),
        relayButton((relay_button_pin < 0)
                        ? NULL
                        : new (std::nothrow) srButton(relay_button_pin)),
        relayCallback(relay_callback)
  {
  }
};

// описание свойств выключателя
struct shSwitchData
{
  String relayName;              // имя ассоциированного с кнопкой удаленного реле
  uint8_t relayFaileCounter;     // количество доступных попыток отправки команды для удаленного реле
  IPAddress relayAddress;        // IP адрес удаленного реле
  String relayDescription;       // описание удаленного реле
  srButton *relayButton;         // указатель на локальную кнопку, привязанную к реле
  String relayType;              // тип удаленного реле - реальное или виртуальное
  srRelayCallback relayCallback; // указатель на Callback-функцию, которая будет вызываться вместо отправки команды удаленному реле

  shSwitchData()
      : relayName(""),
        relayDescription(""),
        relayFaileCounter(SR_RELAY_FAILURE_COUNTER),
        relayAddress(IPAddress(0ul)),
        relayButton(NULL),
        relayType("relay"),
        relayCallback(NULL) {}

  shSwitchData(const String &relay_name,
               int8_t relay_button_pin = -1)
      : relayName(relay_name),
        relayDescription(""),
        relayFaileCounter(SR_RELAY_FAILURE_COUNTER),
        relayAddress(IPAddress(0ul)),
        relayButton((relay_button_pin < 0)
                        ? NULL
                        : new (std::nothrow) srButton(relay_button_pin)),
        relayType("relay"),
        relayCallback(NULL) {}

  shSwitchData(const String &relay_name,
               srRelayCallback relay_callback,
               int8_t relay_button_pin = -1,
               const String &relay_descripton = "")
      : relayName(relay_name),
        relayDescription(relay_descripton),
        relayFaileCounter(SR_RELAY_FAILURE_COUNTER),
        relayAddress(IPAddress(0ul)),
        relayButton((relay_button_pin < 0)
                        ? NULL
                        : new (std::nothrow) srButton(relay_button_pin)),
        relayType("v_but"),
        relayCallback(relay_callback) {}
};

// ==== имена параметров в запросах/ответах ==========

inline const char sr_name_str[] = "name";
inline const char sr_command_str[] = "command";
inline const char sr_response_str[] = "resp";
inline const char sr_for_str[] = "for";
inline const char sr_descr_str[] = "descr";
inline const char sr_module_type_str[] = "m_type";
inline const char sr_relay_type_str[] = "r_type";
inline const char sr_relays_str[] = "relays";
inline const char sr_module_description_str[] = "module_descr";
inline const char sr_module_name_str[] = "module_name";
inline const char sr_udp_port_str[] = "udp_port";
inline const char sr_udp_en_str[] = "udp_en";
inline const char sr_check_interval_str[] = "check_int";
inline const char sr_last_state_str[] = "last";
inline const char sr_ip_addr_str[] = "addr";
inline const char sr_wificonf_str[] = "wificonf";
inline const char sr_tasksconf_str[] = "tasksconf";
inline const char sr_save_state_str[] = "save_state";
inline const char sr_ntp_enabled_str[] = "ntp_enabled";
inline const char sr_ntp_server1_str[] = "ntp_server1";
inline const char sr_ntp_server2_str[] = "ntp_server2";
inline const char sr_ntp_server3_str[] = "ntp_server3";
inline const char sr_unix_str[] = "unix";
inline const char sr_ms_str[] = "ms";
inline const char sr_tz_str[] = "tz";
inline const char sr_tmax_str[] = "tmax";

inline const char sr_t_list_str[] = "t_list";
inline const char sr_r_list_str[] = "r_list";
inline const char sr_state_str[] = "state";
inline const char sr_time_str[] = "time";
inline const char sr_rel_str[] = "rel";
inline const char sr_act_str[] = "act";
inline const char sr_rep_str[] = "rep";

// ==== значения параметров в запросах/ответах =======

inline const char sr_ok_str[] = "ok";
inline const char sr_no_str[] = "no";
inline const char sr_on_str[] = "on";
inline const char sr_off_str[] = "off";
inline const char sr_run_str[] = "run callback";
inline const char sr_relay_str[] = "relay";
inline const char sr_virtual_str[] = "virtual";
inline const char sr_virt_button_str[] = "v_but";
inline const char sr_switch_str[] = "switch";
inline const char sr_set_on_str[] = "set_on";
inline const char sr_set_off_str[] = "set_off";
inline const char sr_respond_str[] = "respond";
inline const char sr_any_str[] = "any_relay";
inline const char sr_relay_module_str[] = "r_module";
inline const char sr_switch_module_str[] = "s_module";
inline const char sr_unknown_str[] = "unknown";

/*
строка запроса от выключателя - имя реле и команда: отозваться, если идет поиск, или выполнить команду
{"name":"any_relay","command":"respond"}
{"name":"relay1","command":"switch"}

строка ответа реле - имя реле, тип модуля, тип реле, описание, на что отвечает и ответ: состояние реле после выполнения команды или "ok" в случае ответа на поиск;
{"name":"relay1","m_type":"r_module","r_type":"relay","descr":"Розетка у окна","for":"switch","resp":"off"}
{"name":"relay1","m_type":"r_module","r_type":"relay","descr":"Розетка у окна","for":"respond","resp":"ok"}
*/

inline const char SR_TEXT_PLAIN[] PROGMEM = "text/plain";
inline const char SR_TEXT_HTML[] PROGMEM = "text/html";
inline const char SR_TEXT_JSON[] PROGMEM = "text/json";
inline const char SR_APP_JSON[] PROGMEM = "application/json";
inline const char SR_RELAY_CONFIG_PAGE[] PROGMEM = "/config_page";
inline const char SR_GET_RELAY_CONFIG[] PROGMEM = "/get_config";
inline const char SR_GET_RELAY_LIST[] PROGMEM = "/get_relay_list";
inline const char SR_SET_CONFIG[] PROGMEM = "/sr_setconfig";
inline const char SR_RESTART[] PROGMEM = "/sr_restart";
inline const char SR_GET_RELAY_STATE[] PROGMEM = "/relay_getstate";
inline const char SR_RELAY_SWITCH[] PROGMEM = "/relay_switch";
inline const char SR_REMOTE_RELAY_SWITCH[] PROGMEM = "/remote_switch";
inline const char SR_TASKS[] PROGMEM = "/sr_tasks";
inline const char SR_TIME_DATA[] PROGMEM = "/time";
inline const char SR_NTP_DATA[] PROGMEM = "/ntp";

// ==== shSRControl class ============================

class shSRControl
{
protected:
  srModuleType moduleFlag;
// ---- константы для работы с JSON ------------------
#if defined(ARDUINO_ARCH_ESP8266)
  const uint16_t CONFIG_SIZE = 2048;
  const uint8_t MAX_TASKS_COUNT = 16;
  const uint8_t MAX_RELAY_COUNT = 10;
//  const uint16_t RELAY_LIST_DATA_SIZE = 256;
#else
  const uint16_t CONFIG_SIZE = 4096;
  const uint8_t MAX_TASKS_COUNT = 32;
  const uint8_t MAX_RELAY_COUNT = 20;
//  const uint16_t RELAY_LIST_DATA_SIZE = 512;
#endif
  const uint16_t RELAY_DATA_SIZE = 1024;

  shRelayData *relayArray = NULL;
  shSwitchData *switchArray = NULL;
  int8_t relayCount = 0;

  // ---- общие данные -------------------------------
#ifdef SH_LOG_OFF
  Print *serial = nullptr;
  bool logOn = false;
#else
  Print *serial = &Serial;
  bool logOn = true;
#endif

  uint32_t checkInterval = SR_DEFAULT_CHECK_INTERVAL;

  srGTCallback gt_callback = NULL;
  uint32_t gt_timeout = 0;
  unsigned long gt_timer = 0;
  bool gt_state = false;

  shSchedulerData *tasksArray = NULL;
  uint8_t tasksCount = 0;

  String relayFileConfigName = "/relay.json";
  String switchFileConfigName = "/switch.json";
  String tasksFileConfigName = "/tasks.json";
  String ntpFileConfigName = "/ntp.json";

  bool ntp_enabled = true;
  String ntp_server1 = "ru.pool.ntp.org";
  String ntp_server2 = "pool.ntp.org";
  String ntp_server3 = "time.google.com";
  time_t tz_offset = 10800;
  int8_t led_for_time_pin = -1;

  String module_description = "";
  String module_name = "";

  shWebServer *http_server = NULL;
  FS *file_system = NULL;
  WiFiUDP *udp = NULL;
  uint16_t udpPort = SR_DEFAULT_UDP_PORT;

  // watchdog udp-приемника. нулевой udp-пакет (empty payload) от любого
  // устройства сети затыкает приемник NetworkUDP на esp32: parsePacket()
  // отбраковывает такой пакет по FIONREAD==0 еще до recvfrom() и навсегда
  // остается в первой строке - прием встанет молча и до перезагрузки.
  // единственный надежный способ оправиться - пересоздать сокет
  uint32_t udpWatchdogInterval = 0; // 0 - watchdog выключен
  uint32_t udpLastRxTime = 0;
  uint32_t udpWatchdogRetryTime = 0;

  String wifi_config_page = "";
  String tasks_config_page = "";
  bool dirtySwitchConfig = false;

  bool save_state_of_relay = false;

  // ---- общие методы -------------------------------

  void getStringValue(String &_var, const String &_val);
  IPAddress get_broadcast_address();
  bool get_value_of_argument(const String &_res,
                             const String &_arg,
                             String &_str,
                             bool allow_empty = false);
  bool get_value_of_argument(DynamicJsonDocument &_doc,
                             const String &_arg,
                             String &_str,
                             bool allow_empty = false);
  bool send_udp_packet(const IPAddress &address, const char *buf, size_t bufSize);
  bool get_udp_string(String &_str, int _size);
  String get_argument(const String &_res, const String &_arg);

  void global_task_tick();
  void http_server_tick();

  virtual void run_local_relay(uint8_t index, bool state);
  virtual void run_remote_relay(uint8_t index, bool state);
  virtual void find_remote_relays() {}

  void handle_udp_watchdog(bool received);

  bool load_setting(srModuleType _mdl, DynamicJsonDocument &doc);

  bool save_config_file(srModuleType _mdl);
  bool save_config_file(srModuleType _mdl, DynamicJsonDocument &doc);
  bool load_config_file(srModuleType _mdl);

  // ---- планировщик задач и время модуля -----------
  bool compare_task_data(const shSchedulerData &a, const shSchedulerData &b);
  void checkTasksList();
  void normalize_task_repeat(shSchedulerData &_task);

  // ---- работа с локальными кнопками ---------------
  bool is_valid_button(uint8_t _idx) const;

  // ---- json ---------------------------------------
  void get_config_json_doc(DynamicJsonDocument &doc, srModuleType _mdl);
  String get_config_json_string(srModuleType _mdl);
  void get_relay_data_json(JsonObject &rel,
                           const String &_name,
                           const String &_descr,
                           const String &r_type = sr_relay_str,
                           const int8_t _last = -1);
  void get_relay_data_json(JsonObject &rel,
                           const String &_name,
                           const String &_descr,
                           const IPAddress &_ip,
                           const String &_type);
  String get_json_string_to_send(const String &_name, const String &_comm);
  String get_json_string_to_send(const String &_name,
                                 const String &_m_type,
                                 const String &_r_type,
                                 const String &_descr,
                                 const String &_comm,
                                 const String &_for);

  // ---- общие реакции сервера ----------------------
  void handleGetConfigPage();
  void handleGetIndexPage();
  void setHttpHandleForScheduler();
  void handleGetConfigSchedulerPage();
  void handleReadTasksSetting();
  void handleWriteTasksSetting();
  void handleReadTimeData();
  void handleWriteTimeData();
  void handleReadNtpData();
  void handleWriteNtpData();
  void handleGetConfig(const String &_msg);
  void handleRestartModule();

public:
  shSRControl() {};

  /**
   * @brief установка порта для отправки/приема udp-пакетов
   *
   * @param _udp_port порт для отправки/приема udp-пакетов; должен быть
   *                  одинаковым для всех связанных модулей
   */
  void setUdpPort(uint16_t _udp_port);

  /**
   * @brief получение текущего порта для отправки/приема udp-пакетов
   *
   * @return uint16_t
   */
  uint16_t getUdpPort() const;

  /**
   * @brief установка интервала watchdog udp-приемника
   *
   * нулевой udp-пакет (пакет без данных) от любого устройства сети может
   * навсегда остановить прием udp на esp32: parsePacket() отбраковывает такой
   * пакет до чтения из сокета и больше не возвращает ни одного пакета, при
   * этом отправка продолжает работать. watchdog пересоздает сокет, если
   * входящих пакетов не было дольше заданного интервала.
   *
   * для модуля реле интервал стоит брать заметно больше времени между
   * обращениями к реле, иначе пересоздание будет срабатывать в простое
   *
   * @param _interval интервал в миллисекундах; 0 отключает watchdog
   */
  void setUdpWatchdog(uint32_t _interval);

  /**
   * @brief получение интервала watchdog udp-приемника
   *
   * @return интервал в миллисекундах, 0 - watchdog отключен
   */
  uint32_t getUdpWatchdog() const;

  /**
   * @brief установка интерфейса для вывода отладочных сообщений
   *
   * @param _serial указатель на интерфейс
   */
  void setSerialObject(Print *_serial);

  /**
   * @brief включение/отключение вывода информации о работе модуля через Serial
   *
   * @param _on  true - включено; false - выключено
   */
  void setLogOnState(bool _on);

  /**
   * @brief включен или отключен вывод информации о работе модуля через Serial
   *
   * @return true
   * @return false
   */
  bool getLogOnState() const;

  /**
   * @brief запуск UDP-интерфейса
   *
   * @param _udp ссылка на экземпляр **WiFiUDP**, который будет использоваться для работы модуля
   * @param _udp_port порт для отправки/приема udp-пакетов; должен быть одинаковым для всех связанных модулей
   *
   * @return true если сервер UDP запущен успешно, иначе false
   */
  bool startUdpInteraction(WiFiUDP *_udp, uint16_t _udp_port);

  /**
   * @brief запуск UDP-интерфейса
   *
   * @param _udp ссылка на экземпляр **WiFiUDP**, который будет использоваться для работы модуля
   *
   * @return true если сервер UDP запущен успешно, иначе false
   */
  bool startUdpInteraction(WiFiUDP *_udp);

  /**
   * @brief установка описания модуля
   *
   * @param _descr новое описание
   */
  void setModuleDescription(const String &_descr);

  /**
   * @brief получение текущего описания модуля
   *
   * @return String
   */
  String getModuleDescription() const;

  /**
   * @brief установка имени модуля
   *
   * @param _name новое имя
   */
  void setModuleName(const String &_name);

  /**
   * @brief получение текущего имени модуля
   *
   * @return String
   */
  String getModuleName() const;

  /**
   * @brief установка нового имени файла для сохранения настроек
   *
   * @param _name новое имя файла
   * @param _mdl тип модуля, для которого нужно получить имя файла конфигурации
   *
   */
  void setFileName(const String &_name, srModuleType _mdl);

  /**
   * @brief получение текущего имени файла конфигурации модуля
   *
   * @param _mdl тип модуля, для которого нужно получить имя файла конфигурации
   *
   * @return String
   */
  String getFileName(srModuleType _mdl) const;

  /**
   * @brief сохранение настроек в файл
   *
   * @param _mdl тип модуля, для которого нужно сохранить настройки
   *
   * @return true
   * @return false
   */
  bool saveConfig(srModuleType _mdl);

  /**
   * @brief считывание и загрузка сохраненных в файле настроек
   *
   * @param _mdl тип модуля, для которого нужно загрузить настройки
   *
   * @return true
   * @return false
   */
  bool loadConfig(srModuleType _mdl);

  /**
   * @brief определение пина для подключения светодиода индикации времени модуля
   *
   * @param _pin номер пина
   */
  void setLedForTime(int8_t _pin);

  /**
   * @brief установить время модуля (без смещения по часовому поясу)
   *
   * @param _now время в формате unix time
   */
  void setTimeToModule(time_t _now);

  /**
   * @brief получить текущее время модуля (без смещения по часовому поясу)
   *
   * @return time_t время в формате unix time
   */
  time_t getTimeFromModule() const;

  /**
   * @brief установить смещение времени по часовому поясу
   *
   * @param _tz смещение в минутах
   */
  void setTimeZoneOffset(time_t _tz);

  /**
   * @brief получить текущее смещение времени по часовому поясу
   *
   * @return time_t смещение в минутах
   */
  time_t getTimeZoneOffset() const;

  /**
   * @brief установка данных для работы с NTP-серверами
   *
   * @param _enabled включение/отключение работы с NTP-серверами
   * @param _tz смещение времени по часовому поясу в минутах (по умолчанию - 3 часа, Московское время)
   * @param _ntp_srv1 первый NTP-сервер
   * @param _ntp_srv2 второй NTP-сервер
   * @param _ntp_srv3 третий NTP-сервер
   */
  void setNtpData(bool _enabled,
                  time_t _tz = 180,
                  const String &_ntp_srv1 = "",
                  const String &_ntp_srv2 = "",
                  const String &_ntp_srv3 = "");

  /**
   * @brief получить статус работы с NTP-серверами
   *
   * @return true - включено, false - выключено
   */
  bool getNtpStatus() const;

  /**
   * @brief получить первый NTP-сервер
   *
   * @return String
   */
  String getNtpServer1() const;

  /**
   * @brief получить второй NTP-сервер
   *
   * @return String
   */
  String getNtpServer2() const;

  /**
   * @brief получить третий NTP-сервер
   *
   * @return String
   */
  String getNtpServer3() const;

  /**
   * @brief добавление задачи в планировщик
   *
   * @param _task структура, описывающая задачу
   *
   * @return true
   * @return false
   */
  bool addTaskToList(shSchedulerData &_task);

  /**
   * @brief поиск задачи с заданными параметрами
   *
   * @param _task структура, описывающая искомую задачу
   *
   * @return uint8_t
   */
  uint8_t findTask(shSchedulerData &_task);

  /**
   * @brief поиск задачи с заданными параметрами
   *
   * @param _time_for_task время срабатывания задачи, минут с начала суток
   * @param _relay_index индекс реле задачи
   * @param _action_for_relay действие с реле (включить/выключить)
   * @param _task_repeat периодичность выполнения задачи
   *
   * @return int8_t индекс найденной задачи в массиве или -1 в случае, если задача не найдена
   *
   */
  int8_t findTask(int32_t _time_for_task,
                  uint8_t _relay_index,
                  bool _action_for_relay,
                  shTaskRepeat _task_repeat);

  /**
   * @brief удаление задачи из списка планировщика
   *
   * @param _idx индекс задачи в списке планировщика
   *
   * @return true
   * @return false
   */
  bool delTaskInList(uint8_t _idx);

  /**
   * @brief получить количество задач в планировщике
   *
   * @param is_active считать только активные задачи
   *
   * @return uint8_t
   */
  uint8_t getTaskCount(bool is_active = false) const;

  /**
   * @brief установить статус задачи - активна / выключена
   *
   * @param _idx индекс задачи в списке планировщика
   * @param _state новый статус задачи
   */
  void setTaskStatus(uint8_t _idx, bool _state);

  /**
   * @brief изменить данные существующей задачи
   *
   * @param _idx индекс задачи в списке планировщика
   * @param _task новые данные задачи
   *
   * @return true
   * @return false
   */
  bool setTaskData(uint8_t _idx, shSchedulerData &_task);

  /**
   * @brief получение текущего состояния кнопки
   *
   * @param _idx индекс в массиве реле, к которому привязана кнопка
   *
   * @return uint8_t
   */
  uint8_t getButtonState(uint8_t _idx) const;

  /**
   * @brief возвращает true, если по результатам последнего вызова метода getButtonState() кнопка нажата
   *
   * @return true
   * @return false
   */
  bool isButtonClosed(uint8_t _idx) const;

  /**
   * @brief определение одновременного нажатия двух кнопок; возвращает true, если в момент возникновения события btn_state кнопки с индексом _idx кнопка _but уже нажата; если метод вернул true, состояние обеих кнопок сбрасывается
   *
   * @param _but кнопка, состояние которой надо проверить в момент возникновения события btn_state текущей кнопки
   * @param btn_state состояние, которое отслеживается методом; по умолчанию обычный клик
   *
   * @return true
   * @return false
   */
  bool isSecondButtonPressed(uint8_t _idx, uint8_t _but_2, uint8_t btn_state = BTN_DOWN);

  /**
   * @brief принудительный сброс состояния кнопки; может понадобиться, если по каким-то причинам нужно, например, исключить возникновение событий BTN_ONECLICK и BTN_DBLCLICK
   *
   */
  void resetButtonState(uint8_t _idx);

  /**
   * @brief установка режима обработки удержания кнопки нажатой
   *
   * @param longclickmode новый режим обработки; возможные варианты - LCM_CONTINUED, LCM_ONLYONCE или LCM_CLICKSERIES
   */
  void setButtonLongClickMode(uint8_t _idx, uint8_t longclickmode);

  /**
   * @brief установка интервала удержания кнопки (значение по умолчанию 1000 мс)
   *
   * @param new_timeout новый интервал в милисекундах
   */
  void setButtonTimeoutOfLongClick(uint8_t _idx, uint16_t new_timeout);

  /**
   * @brief установка интервала подавления дребезга контактов кнопки (значение по умолчанию 50 мс)
   *
   * @param new_timeout
   */
  void setButtonTimeoutOfDebounce(uint8_t _idx, uint16_t new_timeout);

  /**
   * @brief добавление глобальной задачи
   *
   * @param _timeout интервал выполнения задачи, милисекунд
   * @param _callback функция, которая будет вызываться при срабатывании задачи;
   *                  функция не должна принимать никаких аргументов и не должна
   *                  возвращать никаких значений; параметр не должен быть NULL,
   *                  иначе задача добавлена не будет
   * @param _state активна ли задача с момента добавления
   */
  void addGlobalTask(uint32_t _timeout, srGTCallback _callback, bool _state = true);

  /**
   * @brief удаление глобальной задачи
   *
   */
  void delGlobalTask();

  /**
   * @brief запуск выполнения глобальной задачи
   *
   */
  void startGlobalTask();

  /**
   * @brief остановка выполнения глобальной задачи
   *
   */
  void stopGlobalTask();

  /**
   * @brief установка интервала выполнения глобальной задачи; задача должна
   *        быть предварительно добавлена методом addGlobalTask()
   *
   * @param _timeout интервал выполнения задачи, милисекунд; должен быть больше 0,
   *                 иначе метод ничего делать не станет
   * @param _restart перезапускать или нет задачу с новым интервалом
   */
  void setGlobalTaskTimeout(uint32_t _timeout, bool _restart);

  /**
   * @brief получение текущего интервала выполнения глобальной задачи
   *
   * @return uint32
   */
  uint32_t getGlobalTaskTimeout() const;

  /**
   * @brief установка состояния глобальной задачи; задача должна быть
   *        предварительно добавлена методом addGlobalTask()
   *
   * @param _status новое состояние глобальной задачи
   */
  void setGlobalTaskState(bool _state);

  /**
   * @brief получение текущего состояния глобальной задачи
   *
   * @return true
   * @return false
   */
  bool getGlobalTaskState() const;

  /**
   * @brief установка нового сетевого имени реле
   *
   * @param index индекс реле в массиве
   * @param _name новое сетевое имя
   */
  void setRelayName(int8_t index, const String &_name);

  /**
   * @brief получение текущего сетевого имени реле
   *
   * @param index индекс реле в массиве
   *
   * @return String
   */
  String getRelayName(int8_t index) const;

  /**
   * @brief установка нового описания реле
   *
   * @param index индекс реле в массиве
   * @param _descr новое описание
   */
  void setRelayDescription(int8_t index, const String &_descr);

  /**
   * @brief получение текущего описания реле
   *
   * @param index индекс реле в массиве
   *
   * @return String
   */
  String getRelayDescription(int8_t index) const;

  /**
   * @brief настройка звукового сигнала для нажатия кнопок
   *
   * @param _freq частота в Гц
   * @param _dur длительность сигнала в мс
   */
  void setBtnBeepData(uint16_t _freq, uint32_t _dur);
};

// ==== protected ====================================

void shSRControl::getStringValue(String &_var, const String &_val)
{
  _var = (_val != "null") ? _val : "";
}

IPAddress shSRControl::get_broadcast_address()
{
  IPAddress result(0, 0, 0, 0);
  if (WiFi.isConnected())
  {
    result = (uint32_t)WiFi.localIP() | ~((uint32_t)WiFi.subnetMask());
  }
  else
  {
#if defined(ARDUINO_ARCH_ESP32)
    result = WiFi.softAPBroadcastIP();
#else
    ip_info info;
    if (wifi_get_ip_info(SOFTAP_IF, &info))
    {
      result = (uint32_t)WiFi.softAPIP() | ~(info.netmask.addr);
    }
    else
    {
      result = IPAddress(255, 255, 255, 225);
    }
#endif
  }

  return (result);
}

bool shSRControl::get_value_of_argument(const String &_res, const String &_arg, String &_str, bool allow_empty)
{
  DynamicJsonDocument doc(RELAY_DATA_SIZE);

  DeserializationError error = deserializeJson(doc, _res);
  bool result = !error;
  if (result)
  {
    result = get_value_of_argument(doc, _arg, _str, allow_empty);
  }
  else
  {
    SRC_PRINTLN(F("invalid response data"));
    SRC_PRINTLN(error.f_str());
  }

  return result;
}

bool shSRControl::get_value_of_argument(DynamicJsonDocument &_doc,
                                        const String &_arg,
                                        String &_str,
                                        bool allow_empty)
{
  bool result = !_doc[_arg].isNull();

  if (result)
  {
    if (_doc[_arg].as<String>() != "" || allow_empty)
    {
      _str = _doc[_arg].as<String>();
    }
    else
    {
      result = false;
    }
  }

  return result;
}

bool shSRControl::send_udp_packet(const IPAddress &address, const char *buf, size_t bufSize)
{
  bool result = (udp != NULL) ? udp->beginPacket(address, udpPort) : false;
  if (result)
  {
    result = (udp->write(reinterpret_cast<const uint8_t *>(buf), bufSize) == bufSize) &&
             (udp->endPacket() == 1);
  }

  if (!result)
  {
    SRC_PRINT(F("Error sending UDP packet for IP "));
    SRC_PRINT(address);
    SRC_PRINT(F(", remote port: "));
    SRC_PRINTLN((String)udpPort);
  }

  return (result);
}

bool shSRControl::get_udp_string(String &_str, int _size)
{
  if (_size <= 0 || _size > 1024)
  {
    _str = "";
    SRC_PRINTLN(F("Error: too big size of UDP packet"));
#if !defined(ARDUINO_ARCH_ESP8266)
    udp->clear();
#endif
    return false;
  }

  char *res = new (std::nothrow) char[_size + 1];
  if (res == nullptr)
  {
    _str = "";
    SRC_PRINTLN(F("Error: memory allocation failed for UDP packet"));
#if !defined(ARDUINO_ARCH_ESP8266)
    udp->clear();
#endif
    return false;
  }

  int read_bytes = udp->read(res, _size);
  res[read_bytes > 0 ? read_bytes : 0] = 0;
#if !defined(ARDUINO_ARCH_ESP8266)
  udp->clear();
#endif
  _str = String(res);

  delete[] res;
  res = NULL;
  return (read_bytes > 0);
}

String shSRControl::get_argument(const String &_res, const String &_arg)
{
  String result = "";
  get_value_of_argument(_res, _arg, result);
  return result;
}

void shSRControl::global_task_tick()
{
  if (gt_callback != NULL && gt_state && gt_timeout > 0)
  {
    if (millis() - gt_timer >= gt_timeout)
    {
      gt_timer = millis();
      gt_callback();
    }
  }
}

void shSRControl::http_server_tick()
{
  if (http_server != NULL)
  {
    http_server->handleClient();
  }
  delay(1);
}

void shSRControl::run_local_relay(uint8_t index, bool state)
{
  (void)index;
  (void)state;
}

void shSRControl::run_remote_relay(uint8_t index, bool state)
{
  (void)index;
  (void)state;
}

// обслуживает watchdog udp-приемника. вызывается из tick() каждого модуля:
// - если пакет принят - сбрасывает таймер
// - если udpWatchdogInterval > 0 и пакетов не было дольше интервала -
//   пересоздает сокет (лечит зависание от нулевого пакета)
void shSRControl::handle_udp_watchdog(bool received)
{
  uint32_t now = millis();
  if (received)
  {
    udpLastRxTime = now;
    return;
  }
  if (udpWatchdogInterval == 0 || udp == NULL)
  {
    return;
  }
  if (now - udpLastRxTime < udpWatchdogInterval)
  {
    return;
  }
  if (now - udpWatchdogRetryTime < SR_UDP_WATCHDOG_RETRY_PAUSE)
  {
    return;
  }
  udpWatchdogRetryTime = now;
  SRC_PRINTLN(F("UDP watchdog: no packets received, restarting socket"));
  udp->stop();
  if (udp->begin(udpPort))
  {
    SRC_PRINTLN(F("UDP socket restarted OK"));
  }
  else
  {
    SRC_PRINTLN(F("UDP socket restart failed"));
  }
  udpLastRxTime = now;
}

bool shSRControl::load_setting(srModuleType _mdl, DynamicJsonDocument &doc)
{
  if ((uint8_t)_mdl <= 1)
  {
    // только для mtRelay и mtSwitch
    getStringValue(module_description, doc[sr_module_description_str].as<String>());
    getStringValue(module_name, doc[sr_module_name_str].as<String>());
    udpPort = (doc[sr_udp_port_str].isNull()) ? SR_DEFAULT_UDP_PORT
                                              : doc[sr_udp_port_str].as<uint16_t>();

    if (udpPort == 0)
    {
      udpPort = SR_DEFAULT_UDP_PORT;
    }
  }
  int8_t x;
  switch (_mdl)
  {
  case mtRelay:
  {
    x = doc[sr_relays_str].size();
    save_state_of_relay = doc[sr_save_state_str].as<bool>();
    for (int8_t i = 0; i < x && i < relayCount; i++)
    {
      getStringValue(relayArray[i].relayName,
                     doc[sr_relays_str][i][sr_name_str].as<String>());
      getStringValue(relayArray[i].relayDescription,
                     doc[sr_relays_str][i][sr_descr_str].as<String>());
      relayArray[i].relayLastState = doc[sr_relays_str][i][sr_last_state_str].as<bool>();
    }
  }
  break;

  case mtSwitch:
  {
    x = doc[sr_relays_str].size();
    for (int8_t i = 0; i < x && i < relayCount; i++)
    {
      getStringValue(switchArray[i].relayName,
                     doc[sr_relays_str][i][sr_name_str].as<String>());
      if (doc[sr_relays_str][i][sr_name_str].as<String>() == "")
      {
        doc[sr_relays_str][i][sr_descr_str] = "";
      }
      if (switchArray[i].relayCallback != NULL)
      {
        switchArray[i].relayType = sr_virt_button_str;
      }
      else
      {
        getStringValue(switchArray[i].relayType,
                       doc[sr_relays_str][i][sr_relay_type_str].as<String>());
      }
      getStringValue(switchArray[i].relayDescription,
                     doc[sr_relays_str][i][sr_descr_str].as<String>());
      String ip_str;
      IPAddress ip;
      getStringValue(ip_str,
                     doc[sr_relays_str][i][sr_ip_addr_str].as<String>());
      if (ip.fromString(ip_str))
      {
        switchArray[i].relayAddress = ip;
      }
    }
    checkInterval = (doc[sr_check_interval_str].isNull()) ? SR_DEFAULT_CHECK_INTERVAL
                                                          : doc[sr_check_interval_str].as<uint32_t>() * 60000ul;
  }
  break;

  case mtTasks:
  { // проверяем лимит задач, если нужно, ограничиваем размер
    uint8_t count;
    count = (doc[sr_t_list_str].size() > MAX_TASKS_COUNT)
                ? MAX_TASKS_COUNT
                : doc[sr_t_list_str].size();

    delete[] tasksArray;
    tasksArray = NULL;
    tasksArray = new (std::nothrow) shSchedulerData[count];

    tasksCount = 0;
    if (tasksArray != NULL)
    {
      for (JsonObject t_list_item : doc[sr_t_list_str].as<JsonArray>())
      {
        tasksArray[tasksCount].task_status = t_list_item[sr_state_str].as<bool>();
        tasksArray[tasksCount].time_for_task = t_list_item[sr_time_str].as<uint32_t>();
        tasksArray[tasksCount].relay_index = t_list_item[sr_rel_str].as<uint8_t>();
        if (tasksArray[tasksCount].relay_index >= relayCount)
        {
          tasksArray[tasksCount].relay_index = relayCount - 1;
        }

        tasksArray[tasksCount].action_for_relay = t_list_item[sr_act_str].as<bool>();
        tasksArray[tasksCount].task_repeat = (shTaskRepeat)t_list_item[sr_rep_str].as<uint8_t>();
        if (++tasksCount >= count)
        {
          // загружаем не более разрешенного количества
          return (true);
        }
      }
    }
  }
  break;

  case mtNtp:
  {
    ntp_enabled = doc[sr_ntp_enabled_str].as<bool>();
    get_value_of_argument(doc, sr_ntp_server1_str, ntp_server1);
    get_value_of_argument(doc, sr_ntp_server2_str, ntp_server2, true);
    get_value_of_argument(doc, sr_ntp_server3_str, ntp_server3, true);
    time_t tz = doc[sr_tz_str].as<time_t>();
    tz_offset = (tz > 840 * 60) ? 840 * 60 : ((tz < -720 * 60) ? -720 * 60 : tz);

    // применяем новые NTP настройки
    if (ntp_enabled)
    {
      configTzTime("UTC", ntp_server1.c_str(), ntp_server2.c_str(), ntp_server3.c_str());
    }
    else
    {
      sntp_stop();
    }
  }
  break;
  default:
    return (false);
    break;
  }
  return (true);
}

bool shSRControl::save_config_file(srModuleType _mdl)
{
  DynamicJsonDocument doc(CONFIG_SIZE);
  get_config_json_doc(doc, _mdl);
  return (save_config_file(_mdl, doc));
}

bool shSRControl::save_config_file(srModuleType _mdl, DynamicJsonDocument &doc)
{
  if (!file_system)
  {
    return (false);
  }

  String fileName = getFileName(_mdl);

  SRC_PRINT(F("Save settings to file "));
  SRC_PRINTLN(fileName);

  // open/write/close целиком вне действия soft WDT - см. srFlashWdtGuard
  srFlashWdtGuard wdt_guard;

  File configFile;

  // режим "w" уже дает OM_CREATE | OM_TRUNCATE -> SPIFFS_CREAT | SPIFFS_TRUNC,
  // то есть файл обрезается, а не дополняется. предварительный remove() был
  // лишней тяжелой операцией с возможным GC - именно на нем и происходил срыв
  // в soft WDT на esp-01
  configFile = file_system->open(fileName, "w");

  if (!configFile)
  {
    SRC_PRINT(F("Failed to create configuration file: "));
    SRC_PRINTLN(fileName);
    return (false);
  }

  // сериализовать JSON-файл
  srWdtFeedingFile out(configFile);
  bool result = serializeJson(doc, out);
  if (result)
  {
    SRC_PRINTLN(F("OK"));
    if (_mdl == mtSwitch)
    {
      dirtySwitchConfig = false;
    }
  }
  else
  {
    SRC_PRINT(F("Failed to write file "));
    SRC_PRINTLN(fileName);
  }

  configFile.close();
  return (result);
}

bool shSRControl::load_config_file(srModuleType _mdl)
{
  File configFile;
  String fileName = getFileName(_mdl);

  SRC_PRINT(F("Load settings from file "));
  SRC_PRINTLN(fileName);

  // exists/open/deserializeJson/close тоже блокируют CPU в flash - см.
  // srFlashWdtGuard. save_config_file при отсутствии файла попадет под
  // вложенный guard, для чего в нем и нужен счетчик вложенности
  srFlashWdtGuard wdt_guard;

  // находим и открываем для чтения файл конфигурации
  bool result = file_system &&
                file_system->exists(fileName) &&
                (configFile = file_system->open(fileName, "r"));

  // если файл конфигурации не найден, сохранить настройки по умолчанию
  if (!result)
  {
    SRC_PRINTLN(F("Config file not found, default config used."));
    save_config_file(_mdl);
    return (result);
  }
  // Проверяем размер файла, будем использовать файл размером до 2048/4096 байт
  size_t size = configFile.size();
  if (size > CONFIG_SIZE)
  {
    SRC_PRINTLN(F("Configuration file size is too large."));
    configFile.close();
    return (false);
  }

  DynamicJsonDocument doc(CONFIG_SIZE);

  DeserializationError error = deserializeJson(doc, configFile);
  configFile.close();
  if (error)
  {
    SRC_PRINT("Data serialization error: ");
    SRC_PRINTLN(error.f_str());
    SRC_PRINTLN(F("Failed to read config file, default config is used"));
    result = false;
  }
  else
  // Теперь можно получить значения из doc
  {
    result = load_setting(_mdl, doc);
  }
  if (result)
  {
    SRC_PRINTLN(F("OK"));
  }

  return (result);
}

bool shSRControl::compare_task_data(const shSchedulerData &a,
                                    const shSchedulerData &b)
{
  // состояние статуса задачи не учитываем, задача может быть активна или
  // отключена тем не менее она остается той же самой задачей

  bool result = moduleFlag == mtSwitch;

  if (result)
  {
    // для WiFi-выключателя проверяем как обычно
    result = (switchArray != NULL &&
              a.relay_index < relayCount &&
              b.relay_index < relayCount &&
              a.time_for_task == b.time_for_task &&
              a.relay_index == b.relay_index &&
              a.action_for_relay == b.action_for_relay &&
              a.task_repeat == b.task_repeat);
  }
  else
  {
    // для WiFi-реле проверяем с учетом возможности наличия задачи для виртуальных реле
    result = (relayArray != NULL &&
              a.relay_index < relayCount &&
              b.relay_index < relayCount &&
              a.time_for_task == b.time_for_task &&
              a.relay_index == b.relay_index &&
              a.task_repeat == b.task_repeat);
    if (result)
    {
      // результат будет true, если обе задачи для виртуальных реле
      result = (relayArray[a.relay_index].relayCallback != NULL &&
                relayArray[b.relay_index].relayCallback != NULL) ||
               // или обе задачи для локальных реле, и у них одинаковое действие
               (relayArray[a.relay_index].relayCallback == NULL &&
                relayArray[b.relay_index].relayCallback == NULL &&
                a.action_for_relay == b.action_for_relay);
    }
  }

  return result;
}

void shSRControl::checkTasksList()
{
  static unsigned long tasks_timer = 0;
  if (millis() - tasks_timer < 1000ul)
  {
    return;
  }
  tasks_timer = millis();

  static unsigned long ntp_timeout = 30;

  if (time(nullptr) > SR_MIN_VALID_TIME)
  {
    if (led_for_time_pin >= 0)
    {
      digitalWrite(led_for_time_pin, !digitalRead(led_for_time_pin));
    }

    ntp_timeout = 30;
    if (tasksArray != NULL && tasksCount > 0)
    {
      bool is_changed = false;
      // текущая минута локальных суток (0..1439); вычисляется из unix time
      // со смещением часового пояса; корректный modulo для любого tz_offset
      int64_t local = (int64_t)getTimeFromModule() + tz_offset;
      uint32_t cur_minute = (uint32_t)(((local % 86400 + 86400) % 86400) / 60);
      // день недели берется из номера дня локальных суток, а не из tm_wday,
      // т.к. часы модуля идут в UTC и tm_wday может отличаться от локального;
      // epoch (1 января 1970) - четверг, в нашем кодировании это 3
      uint8_t cur_wday = (uint8_t)(((local / 86400) + 3) % 7);
      // срабатывание происходит при смене минуты, а не по совпадению секунд;
      // иначе пропуск тика tick() из-за блокировок в loop() приводил бы к
      // потере задач, пришедшихся на пропущенную секунду
      static uint32_t last_minute = 0xFFFFFFFF;
      if (last_minute == 0xFFFFFFFF)
      {
        // первый запуск после установки времени - просто запоминаем текущую
        // минуту, чтобы не выполнить все задачи сразу
        last_minute = cur_minute;
        return;
      }
      if (cur_minute == last_minute)
      {
        return;
      }
      last_minute = cur_minute;
      for (uint8_t i = 0; i < tasksCount; i++)
      {
        if ((tasksArray[i].task_status) &&
            (tasksArray[i].time_for_task == (int32_t)cur_minute) &&
            (tasksArray[i].relay_index < relayCount))
        {
          if (tasksArray[i].task_repeat == TR_DAILY ||
              tasksArray[i].task_repeat == TR_ONCE ||
              ((uint8_t)tasksArray[i].task_repeat & (1 << cur_wday)))
          {
            switch (moduleFlag)
            {
            case mtRelay:
              run_local_relay(tasksArray[i].relay_index, tasksArray[i].action_for_relay);
              break;
            case mtSwitch:
              run_remote_relay(tasksArray[i].relay_index, tasksArray[i].action_for_relay);
              break;
            default:
              break;
            }

            SRC_PRINTLN(F("The task has been executed successfully"));
            SRC_PRINT(F("time: "));
            SRC_PRINT(tasksArray[i].time_for_task / 60);
            SRC_PRINT(F(":"));
            SRC_PRINTLN(tasksArray[i].time_for_task % 60);
            SRC_PRINT(F("relay: "));
            SRC_PRINTLN((moduleFlag == mtRelay) ? relayArray[tasksArray[i].relay_index].relayName
                                                : switchArray[tasksArray[i].relay_index].relayName);
            SRC_PRINT(F("action: "));
            SRC_PRINTLN(tasksArray[i].action_for_relay ? "on" : "off");

            if (tasksArray[i].task_repeat == TR_ONCE)
            {
              tasksArray[i].task_status = false;
              is_changed = true;
            }
          }
        }
      }
      if (is_changed)
      {
        save_config_file(mtTasks);
      }
    }
  }
  else
  {
    if (led_for_time_pin >= 0)
    {
      digitalWrite(led_for_time_pin, HIGH);
    }

    if (WiFi.isConnected())
    {
      if (ntp_enabled)
      {
        ntp_timeout--;
        if (ntp_timeout == 0)
        {
          ntp_timeout = 30;
          configTzTime("UTC",
                       ntp_server1.c_str(),
                       ntp_server2.c_str(),
                       ntp_server3.c_str());
        }
      }
    }
    else
    {
      ntp_timeout = 30;
    }
  }
}

void shSRControl::normalize_task_repeat(shSchedulerData &_task)
{
  // контроль повторяемости задачи - если выбраны все дни недели, то
  // установить ежедневный повтор
  if (_task.task_repeat == 0x7f || _task.task_repeat == 0xff)
  {
    _task.task_repeat = TR_DAILY;
  }
}

bool shSRControl::is_valid_button(uint8_t _idx) const
{
  bool result = _idx < relayCount;
  if (result)
  {
    switch (moduleFlag)
    {
    case mtRelay:
      result = relayArray != NULL && relayArray[_idx].relayButton != NULL;
      break;
    case mtSwitch:
      result = switchArray != NULL && switchArray[_idx].relayButton != NULL;
      break;
    default:
      result = false;
      break;
    }
  }
  return result;
}

void shSRControl::get_config_json_doc(DynamicJsonDocument &doc, srModuleType _mdl)
{
  if ((uint8_t)_mdl <= 1)
  {
    // только для mtRelay и mtSwitch
    doc[sr_module_description_str] = module_description;
    doc[sr_module_name_str] = module_name;
    doc[sr_udp_port_str] = udpPort;
    doc[sr_udp_en_str] = (uint8_t)(udp != NULL);
    doc[sr_wificonf_str] = wifi_config_page;
    doc[sr_tasksconf_str] = tasks_config_page;
  }

  switch (_mdl)
  {
  case mtRelay:
  {
    JsonArray relays = doc.createNestedArray(sr_relays_str);
    doc[sr_for_str] = sr_relay_str;
    doc[sr_save_state_str] = (byte)save_state_of_relay;

    for (int8_t i = 0; i < relayCount; i++)
    {
      String r_type = (relayArray[i].relayCallback != NULL)
                          ? sr_virtual_str
                          : sr_relay_str;
      JsonObject rel = relays.createNestedObject();
      get_relay_data_json(rel,
                          relayArray[i].relayName,
                          relayArray[i].relayDescription,
                          r_type,
                          (byte)relayArray[i].relayLastState);
    }
  }
  break;

  case mtSwitch:
  {
    JsonArray relays = doc.createNestedArray(sr_relays_str);
    doc[sr_for_str] = sr_switch_str;
    doc[sr_check_interval_str] = checkInterval / 60000ul;

    for (int8_t i = 0; i < relayCount; i++)
    {
      JsonObject rel = relays.createNestedObject();
      get_relay_data_json(rel,
                          switchArray[i].relayName,
                          switchArray[i].relayDescription,
                          switchArray[i].relayAddress,
                          switchArray[i].relayType);
    }
  }
  break;

  case mtTasks:
  {
    JsonArray tasks = doc.createNestedArray(sr_t_list_str);
    if (tasksArray != NULL)
    {
      for (uint8_t i = 0; i < tasksCount; i++)
      {
        if (tasksArray[i].time_for_task >= 0)
        {
          JsonObject task = tasks.createNestedObject();
          task[sr_state_str] = (uint8_t)tasksArray[i].task_status;
          task[sr_time_str] = tasksArray[i].time_for_task;
          task[sr_rel_str] = tasksArray[i].relay_index;
          task[sr_act_str] = (uint8_t)tasksArray[i].action_for_relay;
          task[sr_rep_str] = (uint8_t)tasksArray[i].task_repeat;
        }
      }
    }
  }
  break;

  case mtNtp:
  {
    doc[sr_ntp_enabled_str] = (uint8_t)ntp_enabled;
    doc[sr_ntp_server1_str] = ntp_server1;
    doc[sr_ntp_server2_str] = ntp_server2;
    doc[sr_ntp_server3_str] = ntp_server3;
    doc[sr_tz_str] = tz_offset;
  }
  break;

  default:
    break;
  }
}

String shSRControl::get_config_json_string(srModuleType _mdl)
{
  DynamicJsonDocument doc(CONFIG_SIZE);

  get_config_json_doc(doc, _mdl);

  String _res = "";
  serializeJson(doc, _res);
  return (_res);
}

void shSRControl::get_relay_data_json(JsonObject &rel,
                                      const String &_name,
                                      const String &_descr,
                                      const String &r_type,
                                      const int8_t _last)
{
  if (_last >= 0)
  {
    rel[sr_last_state_str] = _last;
  }
  rel[sr_name_str] = _name;
  rel[sr_descr_str] = _descr;
  rel[sr_relay_type_str] = r_type;
}

void shSRControl::get_relay_data_json(JsonObject &rel,
                                      const String &_name,
                                      const String &_descr,
                                      const IPAddress &_ip,
                                      const String &_type)
{
  rel[sr_name_str] = _name;
  rel[sr_descr_str] = _descr;
  rel[sr_ip_addr_str] = _ip.toString();
  rel[sr_relay_type_str] = _type;
}

String shSRControl::get_json_string_to_send(const String &_name,
                                            const String &_m_type,
                                            const String &_r_type,
                                            const String &_descr,
                                            const String &_comm,
                                            const String &_for)
{
  DynamicJsonDocument doc(RELAY_DATA_SIZE);

  doc[sr_name_str] = _name;
  doc[sr_module_type_str] = _m_type;
  doc[sr_relay_type_str] = _r_type;
  doc[sr_descr_str] = _descr;
  doc[sr_for_str] = _for;
  doc[sr_response_str] = _comm;

  String _res = "";
  serializeJson(doc, _res);

  return (_res);
}

String shSRControl::get_json_string_to_send(const String &_name, const String &_comm)
{
  DynamicJsonDocument doc(RELAY_DATA_SIZE);

  doc[sr_name_str] = _name;
  doc[sr_command_str] = _comm;

  String _res = "";
  serializeJson(doc, _res);

  return (_res);
}

void shSRControl::handleGetConfigPage()
{
  http_server->send_P(200, SR_TEXT_HTML, SR_CONFIG_PAGE);
}

void shSRControl::handleGetIndexPage()
{
  http_server->send_P(200, SR_TEXT_HTML, SR_INDEX_PAGE);
}

void shSRControl::setHttpHandleForScheduler()
{
  if (tasks_config_page.length() > 0)
  {
    // вызов страницы настройки планировщика
    http_server->on(tasks_config_page, HTTP_GET, [this]()
                    { handleGetConfigSchedulerPage(); });
    // заполнение списка задач
    http_server->on(FPSTR(SR_TASKS), HTTP_GET, [this]()
                    { handleReadTasksSetting(); });
    // сохранение списка задач
    http_server->on(FPSTR(SR_TASKS), HTTP_POST, [this]()
                    { handleWriteTasksSetting(); });
    // получение времени модуля
    http_server->on(FPSTR(SR_TIME_DATA), HTTP_GET, [this]()
                    { handleReadTimeData(); });
    // сохранение времени модуля
    http_server->on(FPSTR(SR_TIME_DATA), HTTP_POST, [this]()
                    { handleWriteTimeData(); });
    // получение NTP настроек
    http_server->on(FPSTR(SR_NTP_DATA), HTTP_GET, [this]()
                    { handleReadNtpData(); });
    // сохранение NTP настроек
    http_server->on(FPSTR(SR_NTP_DATA), HTTP_POST, [this]()
                    { handleWriteNtpData(); });

    load_config_file(mtTasks);
    load_config_file(mtNtp);
  }
}

void shSRControl::handleGetConfigSchedulerPage()
{
  http_server->send_P(200, SR_TEXT_HTML, SR_TASK_LIST_PAGE);
}

void shSRControl::handleReadTasksSetting()
{
  // clear() обязателен: иначе createNestedArray добавит второй t_list
  DynamicJsonDocument doc(CONFIG_SIZE);
  doc.clear();

  // получаем список задач
  get_config_json_doc(doc, mtTasks);
  doc[sr_tmax_str] = MAX_TASKS_COUNT;

  JsonArray relays = doc.createNestedArray(sr_r_list_str);
  if ((moduleFlag == mtRelay && relayArray != NULL) ||
      (moduleFlag == mtSwitch && switchArray != NULL))
  {
    // получаем список реле с их типом
    for (uint8_t i = 0; i < relayCount; i++)
    {
      JsonObject rel = relays.createNestedObject();
      rel[sr_name_str] = (moduleFlag == mtRelay) ? relayArray[i].relayName
                                                 : switchArray[i].relayName;
      switch (moduleFlag)
      {
      case mtRelay:
        rel[sr_relay_type_str] = (relayArray[i].relayCallback != NULL)
                                     ? sr_virtual_str
                                     : sr_relay_str;
        break;
      case mtSwitch:
        rel[sr_relay_type_str] = switchArray[i].relayType;
        break;
      default:
        break;
      }
    }
  }

  String json = "";
  serializeJson(doc, json);
  http_server->send(200, FPSTR(SR_APP_JSON), json);
}

void shSRControl::handleWriteTasksSetting()
{
  if (!http_server->hasArg(F("plain")))
  {
    http_server->send(400, FPSTR(SR_TEXT_PLAIN), sr_no_str);
    SRC_PRINTLN(F("The task list could not be saved - the data was not received"));
    return;
  }

  String json = http_server->arg(F("plain"));

  // проверяем, что пришедший текст действительно валидный JSON
  // с массивом t_list — иначе не сохраняем, чтобы не затереть рабочий список
  DynamicJsonDocument doc(CONFIG_SIZE);

  DeserializationError err = deserializeJson(doc, json);
  if (err || !doc["t_list"].is<JsonArray>())
  {
    http_server->send(400, FPSTR(SR_TEXT_PLAIN), sr_no_str);
    SRC_PRINTLN(F("The task list could not be saved - the JSON data format is incorrect"));
    return;
  }

  load_setting(mtTasks, doc);

  save_config_file(mtTasks, doc);

  http_server->send(200, FPSTR(SR_TEXT_HTML), F("OK"));
}

void shSRControl::handleReadTimeData()
{
  struct timeval tv;
  gettimeofday(&tv, nullptr);

  DynamicJsonDocument doc(256);

  doc[sr_unix_str] = (uint32_t)tv.tv_sec;
  doc[sr_ms_str] = (uint32_t)tv.tv_usec / 1000;
  doc[sr_tz_str] = tz_offset;

  String json = "";
  serializeJson(doc, json);

  http_server->send(200, FPSTR(SR_APP_JSON), json);
}

void shSRControl::handleWriteTimeData()
{
  if (http_server->hasArg(F("plain")) == false)
  {
    http_server->send(400, FPSTR(SR_TEXT_PLAIN), sr_no_str);
    SRC_PRINTLN(F("The time could not be synchronized - the data was not received"));
    return;
  }

  String json = http_server->arg(F("plain"));

  DynamicJsonDocument doc(256);

  // Deserialize the JSON document
  DeserializationError error = deserializeJson(doc, json);
  if (!error)
  {
    struct timeval tv = {.tv_sec = (time_t)doc[sr_unix_str].as<uint32_t>(),
                         .tv_usec = (suseconds_t)doc[sr_ms_str].as<uint32_t>() * 1000};
    settimeofday(&tv, nullptr);
    int32_t tz = doc[sr_tz_str].as<time_t>();
    tz = (tz > 840 * 60) ? 840 * 60 : ((tz < -720 * 60) ? -720 * 60 : tz);
    bool save_ntp = (tz != tz_offset);
    tz_offset = tz;
    // если изменилось смещение по часовому поясу, пересохранить настройки
    // NTP - смещение сохраняется там
    if (save_ntp)
    {
      save_config_file(mtNtp);
    }

    tm m_time;
    if (!getLocalTime(&m_time, 0))
    {
      http_server->send(400, FPSTR(SR_TEXT_PLAIN), sr_no_str);
      return;
    }
    http_server->send(200, FPSTR(SR_TEXT_PLAIN), F("OK"));
    return;
  }
  else
  {
    SRC_PRINTLN(F("The time could not be synchronized - the JSON data format is incorrect"));
  }

  http_server->send(400, FPSTR(SR_TEXT_PLAIN), sr_no_str);
}

void shSRControl::handleReadNtpData()
{
  DynamicJsonDocument doc(512);

  get_config_json_doc(doc, mtNtp);

  String json = "";
  serializeJson(doc, json);
  http_server->send(200, FPSTR(SR_APP_JSON), json);
}

void shSRControl::handleWriteNtpData()
{
  if (!http_server->hasArg(F("plain")))
  {
    http_server->send(400, FPSTR(SR_TEXT_PLAIN), sr_no_str);
    SRC_PRINTLN(F("Failed to save NTP data - no data was received"));
    return;
  }

  String json = http_server->arg(F("plain"));
  DynamicJsonDocument doc(512);

  DeserializationError err = deserializeJson(doc, json);
  if (err)
  {
    http_server->send(400, FPSTR(SR_TEXT_PLAIN), sr_no_str);
    SRC_PRINTLN(F("Failed to save NTP data - the JSON data format is incorrect"));
    return;
  }
  // читаем новые значения
  load_setting(mtNtp, doc);

  // сохраняем настройки
  save_config_file(mtNtp);

  http_server->send(200, FPSTR(SR_TEXT_HTML), F("OK"));
}

void shSRControl::handleGetConfig(const String &_msg)
{
  http_server->send(200, FPSTR(SR_TEXT_JSON), _msg);
}

void shSRControl::handleRestartModule()
{
  http_server->send(200, FPSTR(SR_TEXT_HTML), F("<META http-equiv='refresh' content='5;URL=/'><p align='center'>Restart module...</p>"));
  delay(2000);
  ESP.restart();
}

// ==== public =======================================

void shSRControl::setUdpPort(uint16_t _udp_port) { udpPort = _udp_port; }

uint16_t shSRControl::getUdpPort() const { return (udpPort); }

void shSRControl::setUdpWatchdog(uint32_t _interval)
{
  udpWatchdogInterval = _interval;
  // отсчет начинаем с текущего момента, иначе watchdog сработает сразу
  udpLastRxTime = millis();
}

uint32_t shSRControl::getUdpWatchdog() const { return (udpWatchdogInterval); }

void shSRControl::setSerialObject(Print *_serial)
{
  if (_serial != NULL)
  {
    serial = _serial;
  }
}

void shSRControl::setLogOnState(bool _on) { logOn = _on; }

bool shSRControl::getLogOnState() const { return (logOn); }

bool shSRControl::startUdpInteraction(WiFiUDP *_udp, uint16_t _udp_port)
{
  udp = _udp;
  udpPort = _udp_port;
  udpLastRxTime = millis();
  udpWatchdogRetryTime = millis();
  SRC_PRINT(F("Starting UDP..."));
  if (udp->begin(udpPort))
  {
    SRC_PRINTLN(F("OK"));
    SRC_PRINT(F("udp port: "));
    SRC_PRINTLN(udpPort);
    if (moduleFlag == mtSwitch)
    {
      // для модуля выключателя выполнить первичный поиск удаленных реле
      find_remote_relays();
    }
    return true;
  }
  SRC_PRINTLN(F("unsuccessful"));
  return false;
}

bool shSRControl::startUdpInteraction(WiFiUDP *_udp)
{
  return startUdpInteraction(_udp, udpPort);
}

void shSRControl::setModuleDescription(const String &_descr) { module_description = _descr; }

String shSRControl::getModuleDescription() const { return (module_description); }

void shSRControl::setModuleName(const String &_name) { module_name = _name; }

String shSRControl::getModuleName() const { return (module_name); }

void shSRControl::setFileName(const String &_name, srModuleType _mdl)
{
  switch (_mdl)
  {
  case mtRelay:
    relayFileConfigName = _name;
    break;
  case mtSwitch:
    switchFileConfigName = _name;
    break;
  case mtTasks:
    tasksFileConfigName = _name;
    break;
  case mtNtp:
    ntpFileConfigName = _name;
    break;
  default:
    break;
  }
}

String shSRControl::getFileName(srModuleType _mdl) const
{
  switch (_mdl)
  {
  case mtRelay:
    return (relayFileConfigName);
  case mtSwitch:
    return (switchFileConfigName);
  case mtTasks:
    return (tasksFileConfigName);
  case mtNtp:
    return (ntpFileConfigName);
  default:
    return ("");
  }
}

bool shSRControl::saveConfig(srModuleType _mdl)
{
  return (save_config_file(_mdl));
}

bool shSRControl::loadConfig(srModuleType _mdl)
{
  return (load_config_file(_mdl));
}

void shSRControl::setLedForTime(int8_t _pin)
{
  led_for_time_pin = _pin;
  if (led_for_time_pin >= 0)
  {
    pinMode(led_for_time_pin, OUTPUT);
    digitalWrite(led_for_time_pin, HIGH);
  }
}

void shSRControl::setTimeToModule(time_t _now)
{
  struct timeval tv = {.tv_sec = _now, .tv_usec = 0};
  settimeofday(&tv, nullptr);
}

time_t shSRControl::getTimeFromModule() const
{
  struct timeval tv;
  gettimeofday(&tv, nullptr);

  return tv.tv_sec;
}

void shSRControl::setTimeZoneOffset(time_t _tz)
{
  // контроль данных: не меньше -12 часов (-720) и не больше 14 часов (840)
  _tz = (_tz > 840) ? 840 * 60 : ((_tz < -720) ? -720 * 60 : _tz * 60);
  bool is_change = (_tz != tz_offset);
  tz_offset = _tz;
  if (is_change)
  {
    save_config_file(mtNtp);
  }
}

time_t shSRControl::getTimeZoneOffset() const { return tz_offset / 60; }

void shSRControl::setNtpData(bool _enabled,
                             time_t _tz,
                             const String &_ntp_srv1,
                             const String &_ntp_srv2,
                             const String &_ntp_srv3)
{
  ntp_enabled = _enabled;
  // контроль данных: не меньше -12 часов (-720) и не больше 14 часов (840)
  tz_offset = (_tz > 840) ? 840 * 60 : ((_tz < -720) ? -720 * 60 : _tz * 60);
  if (_ntp_srv1.length() > 0)
  {
    ntp_server1 = _ntp_srv1;
  }
  if (_ntp_srv2.length() > 0)
  {
    ntp_server2 = _ntp_srv2;
  }
  if (_ntp_srv3.length() > 0)
  {
    ntp_server3 = _ntp_srv3;
  }

  if (ntp_enabled)
  {
    configTzTime("UTC", ntp_server1.c_str(), ntp_server2.c_str(), ntp_server3.c_str());
  }
  else
  {
    sntp_stop();
  }

  save_config_file(mtNtp);
}

bool shSRControl::getNtpStatus() const { return ntp_enabled; }

String shSRControl::getNtpServer1() const { return ntp_server1; }

String shSRControl::getNtpServer2() const { return ntp_server2; }

String shSRControl::getNtpServer3() const { return ntp_server3; }

bool shSRControl::addTaskToList(shSchedulerData &_task)
{
  // если лимит количества задач достигнут, больше ничего не делать
  if (tasksCount >= MAX_TASKS_COUNT)
  {
    SRC_PRINTLN(F("Failed to add a task - the task limit has been reached"));
    return false;
  }

  // контроль повторяемости задачи - если выбраны все дни недели, то
  // установить ежедневный повтор
  normalize_task_repeat(_task);

  // проверить наличие такой задачи
  int8_t idx = findTask(_task);
  if (idx >= 0)
  {
    // если такая задача найдена, устанавливаем статус задачи в соответствие с
    // _task.task_status и считаем, что задача добавлена успешно
    tasksArray[idx].task_status = _task.task_status;
    SRC_PRINTLN(F("The task already exists, and its status has been updated accordingly"));
    return save_config_file(mtTasks);
  }

  // если задача не была найдена, то добавляем ее в список
  DynamicJsonDocument doc(CONFIG_SIZE);
  doc.clear();
  get_config_json_doc(doc, mtTasks);
  JsonObject task = doc[sr_t_list_str].as<JsonArray>().createNestedObject();
  task[sr_state_str] = (uint8_t)_task.task_status;
  task[sr_time_str] = _task.time_for_task;
  task[sr_rel_str] = _task.relay_index;
  task[sr_act_str] = (uint8_t)_task.action_for_relay;
  task[sr_rep_str] = (uint8_t)_task.task_repeat;

  load_setting(mtTasks, doc);
  SRC_PRINTLN(F("The task has been added successfully"));

  return save_config_file(mtTasks, doc);
}

uint8_t shSRControl::findTask(shSchedulerData &_task)
{
  int8_t result = -1;
  // при добавлении задачи выполняется нормализация поля периодичности
  // выполнения задачи - если заданы все дни недели, то устанавливается
  // режим ежедневного выполнения - TR_DAILY; поэтому перед поиском
  // нормализуем искомое задание
  normalize_task_repeat(_task);

  if (tasksArray != NULL && tasksCount > 0)
  {
    for (uint8_t i = 0; i < tasksCount; i++)
    {
      if (compare_task_data(tasksArray[i], _task))
      {
        result = i;
        break;
      }
    }
  }
  return result;
}

int8_t shSRControl::findTask(int32_t _time_for_task,
                             uint8_t _relay_index,
                             bool _action_for_relay,
                             shTaskRepeat _task_repeat)
{
  shSchedulerData task(true,
                       _time_for_task,
                       _relay_index,
                       _action_for_relay,
                       _task_repeat);
  return findTask(task);
}

bool shSRControl::delTaskInList(uint8_t _idx)
{
  if (_idx >= tasksCount)
  {
    SRC_PRINTLN(F("Invalid index for task deletion"));
    return false;
  }

  uint8_t x = tasksCount;

  tasksArray[_idx].time_for_task = -1;
  DynamicJsonDocument doc(CONFIG_SIZE);
  doc.clear();
  get_config_json_doc(doc, mtTasks);
  load_setting(mtTasks, doc);
  save_config_file(mtTasks, doc);
  if (x - tasksCount == 1)
  {
    SRC_PRINTLN(F("The task has been successfully deleted"));
    return true;
  }
  else
  {
    SRC_PRINTLN(F("Unsuccessful task deletion"));
    return false;
  }
}

uint8_t shSRControl::getTaskCount(bool is_active) const
{
  if (tasksArray == NULL)
  {
    return 0;
  }

  uint8_t result = 0;
  for (uint8_t i = 0; i < tasksCount; i++)
  {
    // задачи с отрицательным временем считаются удаленными
    if (tasksArray[i].time_for_task >= 0)
    {
      // если задано искать только активные задачи, неактивные пропускаем
      if (is_active && !tasksArray[i].task_status)
      {
        continue;
      }
      result++;
    }
  }
  return result;
}

void shSRControl::setTaskStatus(uint8_t _idx, bool _state)
{
  if (_idx < tasksCount)
  {
    tasksArray[_idx].task_status = _state;
    save_config_file(mtTasks);
  }
}

bool shSRControl::setTaskData(uint8_t _idx, shSchedulerData &_task)
{
  if (_idx < tasksCount)
  {
    normalize_task_repeat(_task);

    if (findTask(_task) >= 0)
    {
      SRC_PRINTLN(F("A task with these parameters already exists; the change has not been implemented"));
      return false;
    }

    tasksArray[_idx] = _task;

    SRC_PRINTLN(F("The new task data has been successfully set"));
    return save_config_file(mtTasks);
  }
  return false;
}

uint8_t shSRControl::getButtonState(uint8_t _idx) const
{
  if (!is_valid_button(_idx))
  {
    return BTN_RELEASED;
  }
  switch (moduleFlag)
  {
  case mtRelay:
    return (relayArray[_idx].relayButton->getLastState());
  case mtSwitch:
    return (switchArray[_idx].relayButton->getLastState());
  default:
    return BTN_RELEASED;
  }
}

bool shSRControl::isButtonClosed(uint8_t _idx) const
{
  if (!is_valid_button(_idx))
  {
    return false;
  }
  switch (moduleFlag)
  {
  case mtRelay:
    return (relayArray[_idx].relayButton->isButtonClosed());
  case mtSwitch:
    return (switchArray[_idx].relayButton->isButtonClosed());
  default:
    return false;
  }
}

bool shSRControl::isSecondButtonPressed(uint8_t _idx,
                                        uint8_t _but_2,
                                        uint8_t btn_state)
{
  if (!is_valid_button(_idx) || !is_valid_button(_but_2))
  {
    return false;
  }

  switch (moduleFlag)
  {
  case mtRelay:
    return (relayArray[_idx].relayButton->isSecondButtonPressed(relayArray[_but_2].relayButton,
                                                                btn_state));
  case mtSwitch:
    return (switchArray[_idx].relayButton->isSecondButtonPressed(switchArray[_but_2].relayButton,
                                                                 btn_state));
  default:
    return false;
  }
}

void shSRControl::resetButtonState(uint8_t _idx)
{
  if (!is_valid_button(_idx))
  {
    return;
  }
  switch (moduleFlag)
  {
  case mtRelay:
    relayArray[_idx].relayButton->resetButtonState();
    break;
  case mtSwitch:
    switchArray[_idx].relayButton->resetButtonState();
    break;
  default:
    break;
  }
}

void shSRControl::setButtonLongClickMode(uint8_t _idx, uint8_t longclickmode)
{
  if (!is_valid_button(_idx))
  {
    return;
  }
  switch (moduleFlag)
  {
  case mtRelay:
    relayArray[_idx].relayButton->setLongClickMode(longclickmode);
    break;
  case mtSwitch:
    switchArray[_idx].relayButton->setLongClickMode(longclickmode);
    break;
  default:
    break;
  }
}

void shSRControl::setButtonTimeoutOfLongClick(uint8_t _idx, uint16_t new_timeout)
{
  if (!is_valid_button(_idx))
  {
    return;
  }
  switch (moduleFlag)
  {
  case mtRelay:
    relayArray[_idx].relayButton->setTimeoutOfLongClick(new_timeout);
    break;
  case mtSwitch:
    switchArray[_idx].relayButton->setTimeoutOfLongClick(new_timeout);
    break;
  }
}

void shSRControl::setButtonTimeoutOfDebounce(uint8_t _idx, uint16_t new_timeout)
{
  if (!is_valid_button(_idx))
  {
    return;
  }
  switch (moduleFlag)
  {
  case mtRelay:
    relayArray[_idx].relayButton->setTimeoutOfDebounce(new_timeout);
    break;
  case mtSwitch:
    switchArray[_idx].relayButton->setTimeoutOfDebounce(new_timeout);
    break;
  }
}

void shSRControl::addGlobalTask(uint32_t _timeout, srGTCallback _callback, bool _state)
{
  if (_timeout == 0 || _callback == NULL)
  {
    return;
  }

  gt_callback = _callback;
  gt_timeout = _timeout;
  gt_state = _state;
  gt_timer = millis();
}

void shSRControl::delGlobalTask()
{
  gt_callback = NULL;
  gt_timeout = 0;
  gt_state = false;
}

void shSRControl::startGlobalTask()
{
  if (gt_callback != NULL && gt_timeout > 0)
  {
    gt_state = true;
    gt_timer = millis();
  }
}

void shSRControl::stopGlobalTask()
{
  gt_state = false;
}

void shSRControl::setGlobalTaskTimeout(uint32_t _timeout, bool _restart)
{
  if (_timeout == 0)
  {
    return;
  }

  gt_timeout = _timeout;
  if (_restart)
  {
    startGlobalTask();
  }
}

uint32_t shSRControl::getGlobalTaskTimeout() const { return gt_timeout; }

void shSRControl::setGlobalTaskState(bool _state)
{
  (_state) ? startGlobalTask() : stopGlobalTask();
}

bool shSRControl::getGlobalTaskState() const { return gt_state; }

void shSRControl::setRelayName(int8_t index, const String &_name)
{
  if ((index >= 0) && (index < relayCount))
  {
    switch (moduleFlag)
    {
    case mtRelay:
      if (relayArray != NULL)
      {
        relayArray[index].relayName = _name;
      }
      break;
    case mtSwitch:
      if (switchArray != NULL)
      {
        switchArray[index].relayName = _name;
      }
      break;
    default:
      break;
    }
  }
}

String shSRControl::getRelayName(int8_t index) const
{
  String result = "";
  if ((index >= 0) && (index < relayCount))
  {
    switch (moduleFlag)
    {
    case mtRelay:
      if (relayArray != NULL)
      {
        result = relayArray[index].relayName;
      }
      break;
    case mtSwitch:
      if (switchArray != NULL)
      {
        result = switchArray[index].relayName;
      }
      break;
    default:
      break;
    }
  }

  return (result);
}

void shSRControl::setRelayDescription(int8_t index, const String &_descr)
{
  if ((index >= 0) && (index < relayCount))
  {
    switch (moduleFlag)
    {
    case mtRelay:
      if (relayArray != NULL)
      {
        relayArray[index].relayDescription = _descr;
      }
      break;
    case mtSwitch:
      if (switchArray != NULL)
      {
        switchArray[index].relayDescription = _descr;
      }
      break;
    default:
      break;
    }
  }
}

String shSRControl::getRelayDescription(int8_t index) const
{
  String result = "";
  if ((index >= 0) && (index < relayCount))
  {
    switch (moduleFlag)
    {
    case mtRelay:
      if (relayArray != NULL)
      {
        result = relayArray[index].relayDescription;
      }
      break;
    case mtSwitch:
      if (switchArray != NULL)
      {
        result = switchArray[index].relayDescription;
      }
      break;
    default:
      break;
    }
  }

  return (result);
}

void shSRControl::setBtnBeepData(uint16_t _freq, uint32_t _dur)
{
  bzr.setBtnBeepData(_freq, _dur);
}

// ==== shRelayControl class =========================

/**
 * @brief класс модуля WiFi-реле
 *
 */
class shRelayControl : public shSRControl
{
private:
  void respondToRelayCheck(int8_t index, const IPAddress &remote_ip);
  void receiveUdpPacket(int _size);
  int8_t getRelayIndexByName(const String &_name) const;
  void setState(int8_t relay_index, const String &comm, const IPAddress &remote_ip);

  String get_local_relay_type(int8_t index);
  void switch_local_relay(int8_t index);
  void set_local_relay_state(int8_t index, bool state, bool save_state = true);
  String get_relay_state(int8_t index) const;

  void handleGetRelayConfig();
  void handleRelaySwitch();
  void handleGetRelayState();
  void handleSetRelayConfig();

  void run_local_relay(uint8_t index, bool state) override;
  void run_virtual_relay(uint8_t index);

public:
  /**
   * @brief конструктор
   *
   */
  shRelayControl();

  /**
   * @brief инициализация модуля реле
   *
   * @param _relay_count количество реле
   */
  void init(uint8_t _relay_count);

  /**
   * @brief добавление данных локального реле
   *
   * @param relay_name имя локального реле
   * @param relay_pin пин, к которому подключено реле
   * @param control_level логический уровень, которым управляется реле (HIGH или LOW)
   * @param relay_button_pin пин для подключения локальной кнопки для управления реле или -1, если локальной кнопки нет
   * @param relay_description описание реле
   *
   * @return true если реле добавлено успешно, иначе false
   */
  bool addRelay(const String &relay_name,
                int8_t relay_pin,
                uint8_t control_level,
                int8_t relay_button_pin = -1,
                const String &relay_description = "");

  /**
   * @brief добавление данных виртуального реле
   *
   * @param relay_name имя виртуального реле
   * @param relay_callback callback-функция, которая будет вызываться вместо переключения состояния реле
   * @param relay_button_pin пин для подключения локальной кнопки для управления реле или -1, если локальной кнопки нет
   * @param relay_description описание реле
   *
   * @return true если реле добавлено успешно, иначе false
   */
  bool addVirtualRelay(const String &relay_name,
                       srRelayCallback relay_callback,
                       int8_t relay_button_pin = -1,
                       const String &relay_description = "");

  /**
   * @brief включить/выключить озвучивание нажатия локальных кнопок
   *
   * @param _state новое состояние опции
   * @param _pin пин, к которому подключен буззер
   */
  void setButtonBuzzerState(bool _state, int8_t _pin = -1);

  /**
   * @brief подключение Web-интерфейса
   *
   * @param _server ссылка на экземпляр Web-сервера, с которым будет работать модуль
   * @param _file_system ссылка на экземпляр файловой системы модуля для сохранения файла с настройками
   * @param _tasks_config_page адрес, по которому будет вызываться Web-страница настройки WiFi
   * @param _wifi_config_page адрес, по которому будет вызываться Web-страница настройки WiFi
   */
  void attachWebInterface(shWebServer *_server,
                          FS *_file_system,
                          const String &_tasks_config_page = "",
                          const String &_wifi_config_page = "");

  /**
   * @brief обработка событий модуля
   *
   */
  void tick();

  /**
   * @brief переключение состояния реле
   *
   * @param index индекс реле в массиве
   */
  void switchRelay(int8_t index);

  /**
   * @brief переключение состояния реле
   *
   * @param _name сетевое имя реле
   */
  void switchRelay(const String &_name);

  /**
   * @brief установить состояние реле
   *
   * @param index индекс реле в массиве
   * @param state новое состояние реле; true - включено, иначе выключено;
   */
  void setRelayState(int8_t index, bool state);

  /**
   * @brief установить состояние реле
   *
   * @param _name сетевое имя реле
   * @param state новое состояние реле; true - включено, иначе выключено;
   */
  void setRelayState(const String &_name, bool state);

  /**
   * @brief получение информации о текущем состоянии реле (включено/отключено)
   *
   * @param index  индекс реле в массиве
   *
   * @return String "on" - включено; "off" - отключено
   */
  String getRelayState(int8_t index) const;

  /**
   * @brief получение информации о текущем состоянии реле (включено/отключено)
   *
   * @param _name сетевое имя реле
   *
   * @return String  "on" - включено; "off" - отключено
   */
  String getRelayState(const String &_name) const;

  /**
   * @brief установить состояние всех локальных реле
   *
   * @param state новое состояние реле; true - включено, иначе выключено;
   */
  void setStateForAll(bool state);

  /**
   * @brief сохранение и восстановление последнего состояния реле при перезапуске модуля
   *
   * @param _state новое состояние опции
   */
  void setSaveStateOfRelay(bool _state);

  /**
   * @brief получение текущего состояния опции сохранения и восстановления последнего состояния реле
   *
   * @return true
   * @return false
   */
  bool getSaveStateOfRelay() const;
};

// ==== protected ====================================

void shRelayControl::respondToRelayCheck(int8_t index, const IPAddress &remote_ip)
{
  if ((index >= 0) && (index < relayCount))
  {
    String s = get_json_string_to_send(relayArray[index].relayName,
                                       sr_relay_module_str,
                                       get_local_relay_type(index),
                                       relayArray[index].relayDescription,
                                       sr_ok_str,
                                       sr_respond_str);
    SRC_PRINT(relayArray[index].relayName);
    SRC_PRINT(F(": request received, response - "));
    SRC_PRINTLN(sr_ok_str);
    send_udp_packet(remote_ip, s.c_str(), s.length());
  }
}

void shRelayControl::receiveUdpPacket(int _size)
{
  String _resp;
  IPAddress remoteIP = udp->remoteIP();
  // пакет не прочитан - не отвечаем на него, иначе модуль будет отвечать
  // на мусор и на заведомо неподходящие пакеты
  if (!get_udp_string(_resp, _size))
  {
    return;
  }
  String arg_comm = get_argument(_resp, sr_command_str);
  String arg_name = get_argument(_resp, sr_name_str);

  // если получен запрос на отклик
  if (arg_comm == sr_respond_str)
  {
    if (arg_name == sr_any_str)
    {
      for (uint8_t i = 0; i < relayCount; i++)
      {
        respondToRelayCheck(i, remoteIP);
      }
    }
    else
    {
      respondToRelayCheck(getRelayIndexByName(arg_name), remoteIP);
    }
  }
  // иначе выполнить команду на переключение реле
  else
  {
    if ((arg_comm == sr_switch_str) ||
        (arg_comm == sr_set_on_str) ||
        (arg_comm == sr_set_off_str))
    {
      // всех сразу
      if (arg_name == sr_any_str)
      {
        for (uint8_t i = 0; i < relayCount; i++)
        {
          // виртуальные реле реагируют только на команду switch
          if ((relayArray[i].relayCallback != NULL && arg_comm == sr_switch_str) ||
              (relayArray[i].relayCallback == NULL))
          {
            setState(i, arg_comm, remoteIP);
          }
        }
      }
      // конкретного реле
      else
      {
        int8_t index = getRelayIndexByName(get_argument(_resp, sr_name_str));
        // виртуальные реле реагируют только на команду switch
        if ((index >= 0 && index < relayCount) &&
            ((relayArray[index].relayCallback != NULL && arg_comm == sr_switch_str) ||
             (relayArray[index].relayCallback == NULL)))
        {
          setState(index, arg_comm, remoteIP);
        }
      }
    }
    else
    {
      // ответ о неизвестной команде
      String s = get_json_string_to_send(WiFi.localIP().toString(),
                                         sr_relay_module_str,
                                         sr_relay_module_str,
                                         module_description,
                                         F("unknown command"),
                                         arg_comm);
      send_udp_packet(remoteIP, s.c_str(), s.length());
    }
  }
}

int8_t shRelayControl::getRelayIndexByName(const String &_name) const
{
  int8_t result = -1;
  if (_name.length() > 0)
  {
    for (int8_t i = 0; i < relayCount; i++)
    {
      if (relayArray[i].relayName == _name)
      {
        result = i;
        break;
      }
    }
  }

  return result;
}

void shRelayControl::setState(int8_t relay_index,
                              const String &comm,
                              const IPAddress &remote_ip)
{
  if ((relay_index >= 0) && (relay_index < relayCount))
  {
    String state = "run";
    if (relayArray[relay_index].relayCallback != NULL)
    {
      // виртуальные реле срабатывают только на команду switch
      if (comm == sr_switch_str)
      {
        run_virtual_relay(relay_index);
      }
    }
    else
    {
      if (comm == sr_switch_str)
      {
        switch_local_relay(relay_index);
      }
      else if ((comm == sr_set_on_str) || (comm == sr_set_off_str))
      {
        set_local_relay_state(relay_index, (comm == sr_set_on_str));
      }
      state = get_relay_state(relay_index);
    }

    String s = get_json_string_to_send(relayArray[relay_index].relayName,
                                       sr_relay_module_str,
                                       get_local_relay_type(relay_index),
                                       relayArray[relay_index].relayDescription,
                                       state,
                                       comm);
    send_udp_packet(remote_ip, s.c_str(), s.length());
  }
}

String shRelayControl::get_local_relay_type(int8_t index)
{
  String result = sr_unknown_str;

  if (index >= 0 && index < relayCount)
  {
    result = relayArray[index].relayCallback != NULL ? sr_virtual_str : sr_relay_str;
  }

  return result;
}

void shRelayControl::switch_local_relay(int8_t index)
{
  if ((index >= 0) && (index < relayCount))
  {
    set_local_relay_state(index, !(get_relay_state(index) == sr_on_str));
  }
}

void shRelayControl::set_local_relay_state(int8_t index, bool state, bool save_state)
{
  if ((index >= 0) && (index < relayCount) && relayArray[index].relayPin >= 0)
  {
    if (!relayArray[index].relayControlLevel)
    {
      state = !state;
    }
    digitalWrite(relayArray[index].relayPin, state);
    relayArray[index].relayLastState = get_relay_state(index) == sr_on_str;
    if (save_state_of_relay && save_state)
    {
      save_config_file(mtRelay);
    }
    PRINT_LOCAL_RELAY_STATE(index, get_relay_state(index));
  }
}

String shRelayControl::get_relay_state(int8_t index) const
{
  String result = sr_off_str;

  if ((index >= 0) && (index < relayCount))
  {
    bool state = false;
    if (relayArray[index].relayCallback == NULL)
    {
      state = digitalRead(relayArray[index].relayPin);
      if (!relayArray[index].relayControlLevel)
      {
        state = !state;
      }
    }
    result = (state) ? sr_on_str : sr_off_str;
  }
  return (result);
}

void shRelayControl::handleGetRelayConfig()
{
  handleGetConfig(get_config_json_string(mtRelay));
}

void shRelayControl::handleRelaySwitch()
{
  if (http_server->hasArg(F("plain")))
  {
    String json = http_server->arg(F("plain"));

    int8_t index = get_argument(json, sr_relay_str).toInt();
    if (index < -2 || index >= relayCount)
    {
      SRC_PRINTLN(F("Failed to switch relay, invalid relay index"));
      http_server->send(200, FPSTR(SR_TEXT_HTML), sr_no_str);
      return;
    }

    String comm = get_argument(json, sr_command_str);

    // если задан конкретный индекс
    if (index >= 0)
    {
      if (relayArray[index].relayCallback != NULL)
      {
        // виртуальные реле реагируют только на команду переключить
        if (comm == sr_switch_str)
        {
          run_virtual_relay(index);

          http_server->send(200, FPSTR(SR_TEXT_HTML), sr_off_str);
        }
        else
        {
          http_server->send(200, FPSTR(SR_TEXT_HTML), sr_off_str);
        }
      }
      else
      {
        if (comm == sr_switch_str)
        {
          switch_local_relay(index);
          http_server->send(200, FPSTR(SR_TEXT_HTML), get_relay_state(index));
        }
        else if (comm == sr_set_on_str || comm == sr_set_off_str)
        {
          set_local_relay_state(index, (comm == sr_set_on_str));
          http_server->send(200, FPSTR(SR_TEXT_HTML), get_relay_state(index));
        }
        else
        {
          SRC_PRINTLN(F("Failed to switch relay, invalid command"));
          http_server->send(200, FPSTR(SR_TEXT_HTML), sr_off_str);
        }
      }
    }
    else
    // иначе пришла команда включить/выключить все
    {
      if (comm == sr_set_on_str || comm == sr_set_off_str)
      {
        SRC_PRINT(F("A command has been received for all relays - "));
        SRC_PRINTLN(comm);
        for (int8_t i = 0; i < relayCount; i++)
        {
          // виртуальные реле пропускаем
          if (relayArray[i].relayCallback != NULL)
          {
            continue;
          }
          set_local_relay_state(i, (comm == sr_set_on_str), false);
        }
        if (save_state_of_relay)
        {
          save_config_file(mtRelay);
        }
        http_server->send(200, FPSTR(SR_TEXT_HTML), sr_ok_str);
      }
      else
      {
        SRC_PRINTLN(F("Failed to switch relays, invalid command"));
        http_server->send(200, FPSTR(SR_TEXT_HTML), sr_off_str);
      }
    }
  }
  else
  {
    http_server->send(200, FPSTR(SR_TEXT_HTML), sr_off_str);
  }
}

void shRelayControl::handleGetRelayState()
{
  String _res = "";

  DynamicJsonDocument doc(CONFIG_SIZE);
  JsonArray relays = doc.createNestedArray(sr_relays_str);
  for (int8_t i = 0; i < relayCount; i++)
  {
    JsonObject rel = relays.createNestedObject();
    String r_type = (relayArray[i].relayCallback != NULL)
                        ? sr_virtual_str
                        : sr_relay_str;
    bool state = (relayArray[i].relayCallback != NULL)
                     ? false
                     : get_relay_state(i) == sr_on_str;
    get_relay_data_json(rel,
                        relayArray[i].relayName,
                        relayArray[i].relayDescription,
                        r_type,
                        (byte)state);
  }
  serializeJson(doc, _res);

  http_server->send(200, FPSTR(SR_TEXT_JSON), _res);
}

void shRelayControl::handleSetRelayConfig()
{
  if (http_server->hasArg(F("plain")) == false)
  {
    http_server->send(400, FPSTR(SR_TEXT_HTML), sr_no_str);
    SRC_PRINTLN(F("Failed to save configuration data, no data"));
    return;
  }

  String json = http_server->arg(F("plain"));

  DynamicJsonDocument doc(CONFIG_SIZE);

  DeserializationError error = deserializeJson(doc, json);
  if (error)
  {
    http_server->send(400, FPSTR(SR_TEXT_HTML), sr_no_str);
    SRC_PRINTLN(F("Failed to save configuration data, invalid json data"));
    SRC_PRINTLN(error.f_str());
  }
  else
  {
    http_server->send(200, FPSTR(SR_TEXT_HTML), F("<p align='center'>Save settings...</p>"));

    load_setting(mtRelay, doc);
    save_config_file(mtRelay, doc);
  }
}

void shRelayControl::run_local_relay(uint8_t index, bool state)
{
  if (index >= relayCount || relayArray == NULL)
  {
    return;
  }

  if (relayArray[index].relayCallback != NULL)
  {
    run_virtual_relay(index);
  }
  else
  {
    set_local_relay_state(index, state);
  }
}

void shRelayControl::run_virtual_relay(uint8_t index)
{
  if (index >= relayCount || relayArray == NULL || relayArray[index].relayCallback == NULL)
  {
    return;
  }

  PRINT_LOCAL_RELAY_STATE(index, sr_run_str);
  relayArray[index].relayCallback();
}

// ==== public =======================================

shRelayControl::shRelayControl() { moduleFlag = mtRelay; }

void shRelayControl::init(uint8_t _relay_count)
{
  _relay_count = (_relay_count > MAX_RELAY_COUNT) ? MAX_RELAY_COUNT : _relay_count;

  // защита от утечки памяти при повторном вызове init()
  if (relayArray)
  {
    delete[] relayArray;
  }

  relayArray = new (std::nothrow) shRelayData[_relay_count];
  if (relayArray)
  {
    relayCount = _relay_count;
  }
}

bool shRelayControl::addRelay(const String &relay_name,
                              int8_t relay_pin,
                              uint8_t control_level,
                              int8_t relay_button_pin,
                              const String &relay_description)
{
  bool result = false;
  if (relayCount > 0 && relayArray != NULL)
  {
    for (uint8_t i = 0; i < relayCount; i++)
    {
      // элемент массива реле считается свободным, если не задано имя реле,
      // пин реле (т.е. relayPin < 0) и не задана callback-фукция
      if (relayArray[i].relayName == "" &&
          relayArray[i].relayPin < 0 &&
          relayArray[i].relayCallback == NULL)
      {
        relayArray[i] = shRelayData(relay_name,
                                    relay_pin,
                                    control_level,
                                    relay_button_pin,
                                    relay_description);

        pinMode(relay_pin, OUTPUT);
        digitalWrite(relay_pin, !control_level);
        result = true;
        break;
      }
    }
  }
  return (result);
}

bool shRelayControl::addVirtualRelay(const String &relay_name,
                                     srRelayCallback relay_callback,
                                     int8_t relay_button_pin,
                                     const String &relay_description)
{
  bool result = false;
  if (relayCount > 0 && relayArray != NULL)
  {
    for (uint8_t i = 0; i < relayCount; i++)
    {
      // элемент массива реле считается свободным, если не задано имя реле,
      // пин реле (т.е. relayPin < 0) и не задана callback-фукция
      if (relayArray[i].relayName == "" &&
          relayArray[i].relayPin < 0 &&
          relayArray[i].relayCallback == NULL)
      {
        relayArray[i] = shRelayData(relay_name,
                                    relay_callback,
                                    relay_button_pin,
                                    relay_description);

        result = true;
        break;
      }
    }
  }
  return (result);
}

void shRelayControl::setButtonBuzzerState(bool _state, int8_t _pin)
{
  bzr.setState(_state, _pin);
}

void shRelayControl::attachWebInterface(shWebServer *_server,
                                        FS *_file_system,
                                        const String &_tasks_config_page,
                                        const String &_wifi_config_page)
{
  http_server = _server;
  file_system = _file_system;

  if (load_config_file(mtRelay) && save_state_of_relay)
  {
    for (uint8_t i = 0; i < relayCount; i++)
    {
      if (relayArray[i].relayLastState && relayArray[i].relayPin >= 0)
      {
        uint8_t lev = (relayArray[i].relayControlLevel) ? HIGH : LOW;
        digitalWrite(relayArray[i].relayPin, lev);
      }
    }
  }

  wifi_config_page = _wifi_config_page;
  tasks_config_page = _tasks_config_page;

  if (wifi_config_page.length() > 0 && wifi_config_page[0] != '/')
  {
    wifi_config_page = "/" + wifi_config_page;
  }
  if (tasks_config_page.length() > 0 && tasks_config_page[0] != '/')
  {
    tasks_config_page = "/" + tasks_config_page;
  }

  if (http_server)
  { // вызов стартовой страницы модуля реле
    http_server->on("/", HTTP_GET, [this]()
                    { handleGetIndexPage(); });
    // вызов страницы настройки модуля реле
    http_server->on(FPSTR(SR_RELAY_CONFIG_PAGE), HTTP_GET, [this]()
                    { handleGetConfigPage(); });
    // запрос текущих настроек
    http_server->on(FPSTR(SR_GET_RELAY_CONFIG), HTTP_GET, [this]()
                    { handleGetRelayConfig(); });
    // сохранение настроек
    http_server->on(FPSTR(SR_SET_CONFIG), HTTP_POST, [this]()
                    { handleSetRelayConfig(); });
    // переключение реле
    http_server->on(FPSTR(SR_RELAY_SWITCH), HTTP_POST, [this]()
                    { handleRelaySwitch(); });
    // запрос текущего состояния всех реле
    http_server->on(FPSTR(SR_GET_RELAY_STATE), HTTP_GET, [this]()
                    { handleGetRelayState(); });
    // перезагрузка модуля
    http_server->on(FPSTR(SR_RESTART), HTTP_GET, [this]()
                    { handleRestartModule(); });

    // настройка web-интерфейса планировщика задач
    setHttpHandleForScheduler();
  }
}

void shRelayControl::tick()
{
  // опрос кнопок
  if (relayArray != NULL)
  {
    for (uint8_t i = 0; i < relayCount; i++)
    {
      if (relayArray[i].relayButton != NULL &&
          relayArray[i].relayButton->getButtonState() == BTN_DOWN)
      {
        bzr.btnBeep(); // одиночный пик на каждое нажатие любой кнопки
        if (relayArray[i].relayCallback != NULL)
        {
          run_virtual_relay(i);
        }
        else
        {
          switch_local_relay(i);
        }
      }
    }
  }

  // проверка списка планировщика задач
  checkTasksList();

  // проверка входящих udp-пакетов
  if (udp != NULL)
  {
    int packet_size = udp->parsePacket();
    if (packet_size > 0)
    {
      receiveUdpPacket(packet_size);
    }
    handle_udp_watchdog(packet_size > 0);
  }

  // обработка запросов сервера
  http_server_tick();

  // работаем с глобальной задачей
  global_task_tick();
}

void shRelayControl::switchRelay(int8_t index)
{
  switch_local_relay(index);
}

void shRelayControl::switchRelay(const String &_name)
{
  switch_local_relay(getRelayIndexByName(_name));
}

void shRelayControl::setRelayState(int8_t index, bool state)
{
  set_local_relay_state(index, state);
}

void shRelayControl::setRelayState(const String &_name, bool state)
{
  set_local_relay_state(getRelayIndexByName(_name), state);
}

String shRelayControl::getRelayState(int8_t index) const
{
  return (get_relay_state(index));
}

String shRelayControl::getRelayState(const String &_name) const
{
  return (get_relay_state(getRelayIndexByName(_name)));
}

void shRelayControl::setStateForAll(bool state)
{
  for (int8_t i = 0; i < relayCount; i++)
  {
    set_local_relay_state(i, state, false);
  }
  if (save_state_of_relay)
  {
    save_config_file(mtRelay);
  }
}

void shRelayControl::setSaveStateOfRelay(bool _state)
{
  save_state_of_relay = _state;
}

bool shRelayControl::getSaveStateOfRelay() const
{
  return (save_state_of_relay);
}

// ==== shSwitchControl class ==========================

/**
 * @brief класс модуля WiFi-выключателя
 *
 */
class shSwitchControl : public shSRControl
{
private:
  String listOfRemoteRelays[SR_SIZE_LIST_OF_REMOTE_RELAYS][2];

  void receiveUdpPacket(int _size);
  int8_t getRelayIndexByName(const String &_name) const;

  void switch_remote_relay(int8_t index);
  void set_remote_relay_state(int8_t index, bool state);
  void set_all_remote_relay_state(bool state);
  void send_command_for_relay(int8_t index, const String &command);
  void run_virtual_button(int8_t index);
  void run_remote_relay(uint8_t index, bool state) override;

  void find_remote_relays() override;

  int8_t addRelayToListOfRemoteRelays(const String &relay_name,
                                      const String &relay_type);
  void clearListOfRemoteRelays();
  void handleGetSwitchConfig();
  void handleGetListOfRemoteRelays();
  void handleRemoteRelaySwitch();
  void handleSetSwitchConfig();
  void inject_relay_addresses(DynamicJsonDocument &doc);

public:
  /**
   * @brief конструктор
   *
   */
  shSwitchControl();

  /**
   * @brief инициализация модуля выключателя
   *
   * @param _switch_count количество удаленных реле
   */
  void init(uint8_t _switch_count);

  /**
   * @brief добавление данных удаленного реле
   *
   * @param relay_name имя удаленного реле
   * @param relay_button_pin пин для подключения локальной кнопки для управления реле или -1, если локальной кнопки нет
   *
   * @return true если данные добавлены успешно, иначе false
   */
  bool addRelay(const String &relay_name,
                int8_t relay_button_pin = -1);

  /**
   * @brief добавление виртуальной кнопки
   *
   * @param vb_name имя виртуальной кнопки
   * @param vb_callback функция обратного вызова при нажатии виртуальной кнопки
   * @param button_pin пин для подключения локальной кнопки для управления виртуальной
   *                         кнопкой или -1, если локальной кнопки нет
   * @param vb_description описание виртуальной кнопки
   *
   * @return true если данные добавлены успешно, иначе false
   */
  bool addVirtualButton(const String &vb_name,
                        srRelayCallback vb_callback,
                        int8_t button_pin = -1,
                        const String &vb_description = "");

  /**
   * @brief включить/выключить подачу звукового сигнала об ошибке отправки команды удаленному реле
   *
   * @param _state новое состояние опции
   * @param _pin пин, к которому подключен буззер
   */
  void setErrorBuzzerState(bool _state, int8_t _pin = -1);

  /**
   * @brief получить состояние опции подачи звукового сигнала об ошибке отправки команды удаленному реле
   *
   * @return true
   * @return false
   */
  bool getErrorBuzzerState() const;

  /**
   * @brief установка интервала проверки доступности связанных реле в сети в милисекундах; по умолчанию установлен интервал в 60 секунд
   *
   * @param _timer новое значение в милисекундах
   */
  void setCheckTimer(uint32_t _timer);

  /**
   * @brief получение размера интервала проверки доступности связанных реле в сети в милисекундах;
   *
   * @return uint32_t
   */
  uint32_t getCheckTimer() const;

  /**
   * @brief подключение Web-интерфейса
   *
   * @param _server ссылка на экземпляр Web-сервера, с которым будет работать модуль
   * @param _file_system ссылка на экземпляр файловой системы модуля для сохранения файла с настройками
   * @param _tasks_config_page адрес, по которому будет вызываться Web-страница настройки WiFi
   * @param _wifi_config_page адрес, по которому будет вызываться Web-страница настройки WiFi
   */
  void attachWebInterface(shWebServer *_server,
                          FS *_file_system,
                          const String &_tasks_config_page = "",
                          const String &_wifi_config_page = "");

  /**
   * @brief обработка событий модуля
   *
   */
  void tick();

  /**
   * @brief переключение состояния удаленного реле
   *
   * @param index индекс реле в массиве
   */
  void switchRelay(int8_t index);

  /**
   * @brief переключение состояния удаленного реле
   *
   * @param _name сетевое имя удаленного реле
   */
  void switchRelay(const String &_name);

  /**
   * @brief установить состояние удаленного реле
   *
   * @param index индекс реле в массиве
   * @param state новое состояние реле; true - включено, иначе выключено;
   */
  void setRelayState(int8_t index, bool state);

  /**
   * @brief установить состояние удаленного реле
   *
   * @param _name сетевое имя удаленного реле
   * @param state новое состояние реле; true - включено, иначе выключено;
   */
  void setRelayState(const String &_name, bool state);

  /**
   * @brief установить состояние всех удаленных реле
   *
   * @param state новое состояние реле; true - включено, иначе выключено;
   * @param _self если true - команда на изменения состояния посылается только для реле, ассоциированных с выключателем; иначе команда посылается для всех реле, доступных в сети;
   */
  void setStateForAll(bool state, bool _self = true);

  /**
   * @brief поиск связанных реле в сети
   *
   */
  void findRelays();
};

// ==== protected ====================================

void shSwitchControl::receiveUdpPacket(int _size)
{
  String _resp;
  IPAddress remoteIP = udp->remoteIP();
  // пакет не прочитан - не отвечаем на него, иначе модуль будет отвечать
  // на мусор и на заведомо неподходящие пакеты
  if (!get_udp_string(_resp, _size))
  {
    return;
  }

  String arg_for = get_argument(_resp, sr_for_str);
  String arg_name = get_argument(_resp, sr_name_str);
  String arg_command = get_argument(_resp, sr_command_str);

  // если получен запрос на отклик
  if (arg_name == sr_any_str && arg_command == sr_respond_str)
  {
    SRC_PRINT(module_name);
    SRC_PRINT(F(": request received, response - "));
    SRC_PRINTLN(sr_ok_str);
    String str = get_json_string_to_send(module_name,
                                         sr_switch_module_str,
                                         sr_switch_module_str,
                                         module_description,
                                         sr_ok_str,
                                         sr_respond_str);
    send_udp_packet(remoteIP, str.c_str(), str.length());
    return;
  }
  // иначе обработать ответ реле на посланную команду

  // далее работаем только с пакетами от модулей реле
  if (get_argument(_resp, sr_module_type_str) == sr_relay_module_str)
  {
    // если имя пустое - ничего не делаем
    if (arg_name.length() == 0)
    {
      SRC_PRINT(F("Invalid relay name with IP: "));
      SRC_PRINTLN(remoteIP.toString());
      return;
    }

    String r_type = get_argument(_resp, sr_relay_type_str);
    if (r_type == "")
    {
      r_type = sr_unknown_str;
    }

    // добавляем реле в список доступных
    addRelayToListOfRemoteRelays(arg_name, r_type);

    int8_t relay_index = getRelayIndexByName(arg_name);
    if (relay_index >= 0)
    {
      // если реле найдено в списке и это не виртуальная кнопка
      if (switchArray[relay_index].relayType != sr_virt_button_str)
      {
        // сбросить счетчик реле
        switchArray[relay_index].relayFaileCounter = SR_RELAY_FAILURE_COUNTER;
        if (arg_for == sr_respond_str)
        {
          String descr = get_argument(_resp, sr_descr_str);

          // если изменилось описание, адрес или тип любого реле, поднимаем флаг сохранения конфига
          if ((switchArray[relay_index].relayDescription != descr) ||
              (switchArray[relay_index].relayAddress != remoteIP) ||
              (switchArray[relay_index].relayType != r_type))
          {
            dirtySwitchConfig = true;
          }

          switchArray[relay_index].relayDescription = descr;
          switchArray[relay_index].relayAddress = remoteIP;
          switchArray[relay_index].relayType = r_type;
          SRC_PRINT(switchArray[relay_index].relayName);
          SRC_PRINT(F(" found, IP address: "));
          SRC_PRINTLN(switchArray[relay_index].relayAddress);
        }
        else if (arg_for == sr_switch_str ||
                 arg_for == sr_set_on_str ||
                 arg_for == sr_set_off_str)
        {
          SRC_PRINT(switchArray[relay_index].relayName);
          SRC_PRINT(F(" response - "));
          SRC_PRINTLN(get_argument(_resp, sr_response_str));
        }
      }
    }
    else
    {
      // если имя ответившего реле модулю неизвестно
      SRC_PRINT(F("Relay "));
      SRC_PRINT(arg_name);
      SRC_PRINT(F(", "));
      SRC_PRINT(get_argument(_resp, sr_descr_str));
      SRC_PRINT(F("; IP address: "));
      SRC_PRINT(remoteIP.toString());
      SRC_PRINT(F("; response - "));
      SRC_PRINTLN(get_argument(_resp, sr_response_str));
    }
  }
}

int8_t shSwitchControl::getRelayIndexByName(const String &_name) const
{
  int8_t result = -1;
  if (_name.length() > 0)
  {
    for (int8_t i = 0; i < relayCount; i++)
    {
      if (switchArray[i].relayName == _name)
      {
        result = i;
        break;
      }
    }
  }

  return result;
}

void shSwitchControl::switch_remote_relay(int8_t index)
{
  send_command_for_relay(index, sr_switch_str);
}

void shSwitchControl::set_remote_relay_state(int8_t index, bool state)
{
  String _str = (state) ? sr_set_on_str : sr_set_off_str;
  send_command_for_relay(index, _str);
}

void shSwitchControl::set_all_remote_relay_state(bool state)
{
  if (WiFi.isConnected())
  {
    IPAddress broadcastAddress = get_broadcast_address();

    String st = (state) ? sr_set_on_str : sr_set_off_str;
    String s = get_json_string_to_send(sr_any_str, st);
    SRC_PRINT(F("Sending a request to set the state for all remote relays: "));
    SRC_PRINTLN(st);
    SRC_PRINT(F("Broadcast address: "));
    SRC_PRINTLN(broadcastAddress);
    send_udp_packet(broadcastAddress, s.c_str(), s.length());
  }
  else
  {
    bzr.startBuzzer(3);
    SRC_PRINTLN(F("Failed to send command to remote relay, connection lost"));
  }
}

void shSwitchControl::send_command_for_relay(int8_t index, const String &command)
{
  if (WiFi.isConnected())
  {
    if ((index >= 0) &&
        (index < relayCount) &&
        (switchArray[index].relayName != emptyString) &&
        (switchArray[index].relayType != sr_virt_button_str))
    {
      // команда отправляется только при условии, что это не виртуальная кнопка, счетчик отказов этого реле больше нуля
      // и IP этого реле задано
      if (switchArray[index].relayFaileCounter > 0 &&
          switchArray[index].relayAddress != IPAddress(0ul))
      {
        String s = get_json_string_to_send(switchArray[index].relayName,
                                           command);
        SRC_PRINTLN(F("Sending a command to remote relay"));
        SRC_PRINT(F("Relay name: "));
        SRC_PRINT(switchArray[index].relayName);
        SRC_PRINT(F("; IP: "));
        SRC_PRINT(switchArray[index].relayAddress);
        SRC_PRINT(F("; command: "));
        SRC_PRINTLN(command);
        // уменьшить счетчик отказов реле - после трех отказов реле считается
        // потерянным; если реле отзовется, то счетчик снова сбрасывается
        switchArray[index].relayFaileCounter -= 1;
        send_udp_packet(switchArray[index].relayAddress, s.c_str(), s.length());
      }
      else
      {
        bzr.startBuzzer(2);
        SRC_PRINT(F("Relay "));
        SRC_PRINT(switchArray[index].relayName);
        SRC_PRINTLN(F(" not found!"));
        find_remote_relays();
      }
    }
  }
  else
  {
    bzr.startBuzzer(3);
    SRC_PRINTLN(F("Failed to send command to remote relay, connection lost"));
  }
}

void shSwitchControl::run_virtual_button(int8_t index)
{
  if ((index >= 0) &&
      (index < relayCount) &&
      (switchArray[index].relayType == sr_virt_button_str))
  {
    if (switchArray[index].relayCallback != NULL)
    {
      SRC_PRINT(F("Virtual button "));
      SRC_PRINT(switchArray[index].relayName);
      SRC_PRINT(F(" - "));
      SRC_PRINTLN(sr_run_str);
      switchArray[index].relayCallback();
    }
    else
    {
      SRC_PRINTLN(F("The callback for the virtual button has not been added"));
    }
  }
}

void shSwitchControl::run_remote_relay(uint8_t index, bool state)
{
  if (index >= relayCount || switchArray == NULL)
  {
    return;
  }

  if (switchArray[index].relayType == sr_virtual_str)
  {
    if (switchArray[index].relayAddress != IPAddress(0ul))
    {
      switch_remote_relay(index);
    }
  }
  else if (switchArray[index].relayType == sr_relay_str)
  {
    if (switchArray[index].relayAddress != IPAddress(0ul))
    {
      set_remote_relay_state(index, state);
    }
  }
  else if (switchArray[index].relayType == sr_virt_button_str)
  {
    run_virtual_button(index);
  }
}

void shSwitchControl::find_remote_relays()
{
  IPAddress broadcastAddress = get_broadcast_address();

  String s = get_json_string_to_send(sr_any_str, sr_respond_str);
  SRC_PRINTLN(F("Sending a request to verify the IP addresses of remote relays"));
  SRC_PRINT(F("Broadcast address: "));
  SRC_PRINTLN(broadcastAddress);
  send_udp_packet(broadcastAddress, s.c_str(), s.length());
}

int8_t shSwitchControl::addRelayToListOfRemoteRelays(const String &relay_name,
                                                     const String &relay_type)
{
  if (relay_name.length() > 0)
  {
    for (uint8_t i = 0; i < SR_SIZE_LIST_OF_REMOTE_RELAYS; i++)
    {
      // если строка в списке есть, просто обновляем тип
      if (listOfRemoteRelays[i][0] == relay_name)
      {
        listOfRemoteRelays[i][1] = relay_type;
        return i;
      }
    }

    // если строка не в списке, добавляем
    for (uint8_t i = 0; i < SR_SIZE_LIST_OF_REMOTE_RELAYS; i++)
    {
      if (listOfRemoteRelays[i][0].length() == 0)
      {
        listOfRemoteRelays[i][0] = relay_name;
        listOfRemoteRelays[i][1] = relay_type;
        return i;
      }
    }
  }

  return -1;
}

void shSwitchControl::clearListOfRemoteRelays()
{
  for (uint8_t i = 0; i < SR_SIZE_LIST_OF_REMOTE_RELAYS; i++)
  {
    listOfRemoteRelays[i][0] = "";
    listOfRemoteRelays[i][1] = "";
  }
}

void shSwitchControl::handleGetSwitchConfig()
{
  handleGetConfig(get_config_json_string(mtSwitch));
}

void shSwitchControl::handleGetListOfRemoteRelays()
{
  DynamicJsonDocument doc(RELAY_DATA_SIZE);
  JsonArray relays = doc.createNestedArray(sr_relays_str);

  for (uint8_t i = 0; i < SR_SIZE_LIST_OF_REMOTE_RELAYS; i++)
  {
    if (listOfRemoteRelays[i][0].length() > 0)
    {
      JsonObject rel = relays.createNestedObject();
      rel[sr_relay_str] = listOfRemoteRelays[i][0];
      rel[sr_relay_type_str] = listOfRemoteRelays[i][1];
    }
  }

  String res;
  serializeJson(doc, res);
  handleGetConfig(res);
}

void shSwitchControl::handleRemoteRelaySwitch()
{
  if (http_server->hasArg(F("plain")))
  {
    String json = http_server->arg(F("plain"));

    int8_t index = get_argument(json, sr_relay_str).toInt();
    if (index < -2 || index >= relayCount)
    {
      SRC_PRINTLN(F("Failed to switch relay, invalid relay index"));
      http_server->send(200, FPSTR(SR_TEXT_HTML), sr_no_str);
      return;
    }

    String comm = get_argument(json, sr_command_str);

    // если задан конкретный индекс
    if (index >= 0)
    {
      if (comm == sr_switch_str)
      {
        if (switchArray[index].relayType == sr_virt_button_str)
        {
          run_virtual_button(index);
        }
        else
        {
          switch_remote_relay(index);
        }
        http_server->send(200, FPSTR(SR_TEXT_HTML), sr_ok_str);
      }
      else if (comm == sr_set_on_str || comm == sr_set_off_str)
      {
        if (switchArray[index].relayType != sr_virt_button_str)
        {
          set_remote_relay_state(index, (comm == sr_set_on_str));
        }
        http_server->send(200, FPSTR(SR_TEXT_HTML), sr_ok_str);
      }
      else
      {
        SRC_PRINTLN(F("Failed to switch remote relays, invalid command"));
        http_server->send(200, FPSTR(SR_TEXT_HTML), sr_no_str);
      }
    }
    else
    // иначе пришла команда включить/выключить все
    {
      if (comm == sr_set_on_str || comm == sr_set_off_str)
      {
        SRC_PRINT(F("A command has been received for all relays - "));
        SRC_PRINTLN(comm);
        for (int8_t i = 0; i < relayCount; i++)
        {
          if (switchArray[i].relayType != sr_virtual_str &&
              switchArray[i].relayType != sr_virt_button_str)
          {
            set_remote_relay_state(i, (comm == sr_set_on_str));
          }
        }
        http_server->send(200, FPSTR(SR_TEXT_HTML), sr_ok_str);
      }
      else
      {
        SRC_PRINTLN(F("Failed to switch relays, invalid command"));
        http_server->send(200, FPSTR(SR_TEXT_HTML), sr_no_str);
      }
    }
  }
  else
  {
    http_server->send(200, FPSTR(SR_TEXT_HTML), sr_no_str);
  }
}

void shSwitchControl::handleSetSwitchConfig()
{
  if (http_server->hasArg(F("plain")) == false)
  {
    http_server->send(400, FPSTR(SR_TEXT_HTML), sr_no_str);
    SRC_PRINTLN(F("Failed to save configuration data, no data"));
    return;
  }

  String json = http_server->arg(F("plain"));

  DynamicJsonDocument doc(CONFIG_SIZE);

  DeserializationError error = deserializeJson(doc, json);
  if (error)
  {
    http_server->send(400, FPSTR(SR_TEXT_HTML), sr_no_str);
    SRC_PRINTLN(F("Failed to save configuration data, invalid json data"));
    SRC_PRINTLN(error.f_str());
  }
  else
  {
    http_server->send(200, FPSTR(SR_TEXT_HTML), F("<p align='center'>Save settings...</p>"));

    if (!doc[sr_udp_port_str].isNull())
    {
      if (doc[sr_udp_port_str].as<uint16_t>() != udpPort)
      {
        // если изменился номер порта, очистить список доступных удаленных реле
        // потому что с новым портом реле из списка станут недоступными
        clearListOfRemoteRelays();
      }
    }

    load_setting(mtSwitch, doc);
    // браузер не передает addr, поэтому дополняем полученный JSON адресами
    // удаленных реле из памяти, чтобы не выделять дополнительно память для
    // doc еще и в save_config_file(), для той же esp-01 это непозволительная
    // роскошь; возможно, это поможет избежать краха МК во время сохранения
    // настроек в Web-интерфейсе, которые иногда имели место быть
    inject_relay_addresses(doc);
    save_config_file(mtSwitch, doc);
    find_remote_relays();
  }
}

void shSwitchControl::inject_relay_addresses(DynamicJsonDocument &doc)
{
  if (switchArray == NULL)
  {
    return;
  }

  JsonArray relays = doc[sr_relays_str];
  int8_t count = (int8_t)relays.size();
  if (count > relayCount)
  {
    count = relayCount;
  }

  for (int8_t i = 0; i < count; i++)
  {
    if (relays[i][sr_name_str] != "")
    {
      // адрес и тип удаленного реле добавляем только если имя реле непустое
      relays[i][sr_ip_addr_str] = switchArray[i].relayAddress.toString();
      relays[i][sr_relay_type_str] = switchArray[i].relayType;
    }
  }
}

// ==== public =======================================

shSwitchControl::shSwitchControl() { moduleFlag = mtSwitch; }

void shSwitchControl::init(uint8_t _switch_count)
{
  _switch_count = (_switch_count > MAX_RELAY_COUNT) ? MAX_RELAY_COUNT : _switch_count;

  // защита от утечки памяти при повторном вызове init()
  if (switchArray)
  {
    delete[] switchArray;
  }

  switchArray = new (std::nothrow) shSwitchData[_switch_count];
  if (switchArray)
  {
    relayCount = _switch_count;
  }
}

bool shSwitchControl::addRelay(const String &relay_name,
                               int8_t relay_button_pin)
{
  bool result = false;
  if (relayCount > 0 && switchArray != NULL)
  {
    for (uint8_t i = 0; i < relayCount; i++)
    {
      if (switchArray[i].relayName == "")
      {
        switchArray[i] = shSwitchData(relay_name,
                                      relay_button_pin);

        result = true;
        break;
      }
    }
  }
  return (result);
}

bool shSwitchControl::addVirtualButton(const String &vb_name,
                                       srRelayCallback vb_callback,
                                       int8_t button_pin,
                                       const String &vb_description)
{
  bool result = false;
  if (relayCount > 0 && switchArray != NULL)
  {
    for (uint8_t i = 0; i < relayCount; i++)
    {
      if (switchArray[i].relayName == "" &&
          switchArray[i].relayCallback == NULL)
      {
        switchArray[i] = shSwitchData(vb_name,
                                      vb_callback,
                                      button_pin,
                                      vb_description);

        result = true;
        break;
      }
    }
  }
  return (result);
}
void shSwitchControl::setErrorBuzzerState(bool _state, int8_t _pin)
{
  bzr.setState(_state, _pin);
}

bool shSwitchControl::getErrorBuzzerState() const { return (bzr.getState()); }

void shSwitchControl::setCheckTimer(uint32_t _timer) { checkInterval = _timer; }

uint32_t shSwitchControl::getCheckTimer() const { return (checkInterval); }

void shSwitchControl::attachWebInterface(shWebServer *_server,
                                         FS *_file_system,
                                         const String &_tasks_config_page,
                                         const String &_wifi_config_page)
{
  http_server = _server;
  file_system = _file_system;

  tasks_config_page = _tasks_config_page;
  wifi_config_page = _wifi_config_page;

  if (tasks_config_page.length() > 0 && tasks_config_page[0] != '/')
  {
    tasks_config_page = "/" + tasks_config_page;
  }
  if (wifi_config_page.length() > 0 && wifi_config_page[0] != '/')
  {
    wifi_config_page = "/" + wifi_config_page;
  }

  load_config_file(mtSwitch);

  if (http_server)
  { // вызов стартовой страницы модуля выключателя
    http_server->on("/", HTTP_GET, [this]()
                    { handleGetIndexPage(); });
    // вызов страницы настройки модуля выключателей
    http_server->on(FPSTR(SR_RELAY_CONFIG_PAGE), HTTP_GET, [this]()
                    { handleGetConfigPage(); });
    // запрос текущих настроек
    http_server->on(FPSTR(SR_GET_RELAY_CONFIG), HTTP_GET, [this]()
                    { handleGetSwitchConfig(); });
    // запрос списка доступных реле
    http_server->on(FPSTR(SR_GET_RELAY_LIST), HTTP_GET, [this]()
                    { handleGetListOfRemoteRelays(); });
    // сохранение настроек
    http_server->on(FPSTR(SR_SET_CONFIG), HTTP_POST, [this]()
                    { handleSetSwitchConfig(); });
    // переключение реле
    http_server->on(FPSTR(SR_REMOTE_RELAY_SWITCH), HTTP_POST, [this]()
                    { handleRemoteRelaySwitch(); });
    // перезагрузка модуля
    http_server->on(FPSTR(SR_RESTART), HTTP_GET, [this]()
                    { handleRestartModule(); });

    // настройка web-интерфейса планировщика задач
    setHttpHandleForScheduler();
  }
}

void shSwitchControl::tick()
{
  // опрос кнопок
  if (switchArray != NULL)
  {
    for (uint8_t i = 0; i < relayCount; i++)
    {
      if (switchArray[i].relayButton != NULL &&
          switchArray[i].relayButton->getButtonState() == BTN_DOWN)
      {
        bzr.btnBeep(); // одиночный пик на каждое нажатие любой кнопки
        if (switchArray[i].relayType != sr_virt_button_str)
        {
          switch_remote_relay(i);
        }
        else
        {
          run_virtual_button(i);
        }
      }
    }
  }

  // проверка списка планировщика задач
  checkTasksList();

  // проверка доступности реле через заданный интервал
  static unsigned long checkTimer = 0;
  if (checkInterval > 0 && millis() - checkTimer >= checkInterval)
  {
    checkTimer = millis();
    find_remote_relays();
  }

  // проверка входящих udp-пакетов
  if (udp != NULL)
  {
    int packet_size = udp->parsePacket();
    if (packet_size > 0)
    {
      receiveUdpPacket(packet_size);
    }
    handle_udp_watchdog(packet_size > 0);
  }

  // сохранение настроек по итогам опроса удаленных реле;
  // сохранение работает раз в минуту при условии, что имеются изменения
  static unsigned long saveTimer = 0;
  if (millis() - saveTimer >= 60000ul)
  {
    saveTimer = millis();
    if (dirtySwitchConfig)
    {
      save_config_file(mtSwitch);
    }
  }

  // обработка запросов сервера
  http_server_tick();

  // работаем с глобальной задачей
  global_task_tick();
}

void shSwitchControl::switchRelay(int8_t index)
{
  if ((index >= 0) &&
      (index < relayCount))
  {
    if (switchArray[index].relayType == sr_virt_button_str)
    {
      run_virtual_button(index);
    }
    else
    {
      switch_remote_relay(index);
    }
  }
}

void shSwitchControl::switchRelay(const String &_name)
{
  switchRelay(getRelayIndexByName(_name));
}

void shSwitchControl::setRelayState(int8_t index, bool state)
{
  set_remote_relay_state(index, state);
}

void shSwitchControl::setRelayState(const String &_name, bool state)
{
  set_remote_relay_state(getRelayIndexByName(_name), state);
}

void shSwitchControl::setStateForAll(bool state, bool _self)
{
  if (_self)
  {
    for (uint8_t i = 0; i < relayCount; i++)
    {
      set_remote_relay_state(i, state);
    }
  }
  else
  {
    set_all_remote_relay_state(state);
  }
}

void shSwitchControl::findRelays()
{
  find_remote_relays();
}
