#pragma once

#include <Arduino.h>

// ==== защита soft WDT при операциях с flash =========
//
// на esp8266 операции с flash не кормят soft WDT: ни мусорщик SPIFFS
// (spiffs_gc.cpp), ни ядро файловой системы (spiffs_nucleus.cpp) не вызывают
// ни yield(), ни system_soft_wdt_feed(). при этом ESP.wdtEnable(N) в ядре
// 3.1.2 игнорирует аргумент (обращение к system_soft_wdt_restart() без
// установки таймаута), так что расширить таймаут невозможно. остается только
// снимать watchdog на время операции.
//
// это безопасно: чтение/запись файла конфигурации заведомо короче 6 секунд,
// после которых срабатывает неотключаемый hard WDT.

// разкармливание watchdog между блоками записи. нужно на esp32, где watchdog
// не снимается, и как вторая линия защиты: мусорщик SPIFFS может сработать
// внутри одного File::write(), между вызовами его не поймать
static inline void sr_feed_watchdog()
{
#if defined(ARDUINO_ARCH_ESP8266)
  ESP.wdtFeed();
#else
  yield();
#endif
}

class srWdtFeedingFile : public Print
{
public:
  srWdtFeedingFile(File &_file, size_t _chunk = 128)
      : configFile(_file), chunk(_chunk), pending(0)
  {
  }

  size_t write(uint8_t b) override
  {
    return write(&b, 1);
  }

  size_t write(const uint8_t *buffer, size_t size) override
  {
    size_t written = configFile.write(buffer, size);
    pending += written;
    if (pending >= chunk)
    {
      pending = 0;
      sr_feed_watchdog();
    }
    return written;
  }

private:
  File &configFile;
  size_t chunk;
  size_t pending;
};

// счетчик вложенности: load_config_file вызывает save_config_file, когда
// файл не найден. без счетчика первый деструктор вернул бы watchdog в строй
// раньше времени.
inline int8_t &sr_wdt_depth()
{
  static int8_t depth = 0;
  return depth;
}

class srFlashWdtGuard
{
public:
  srFlashWdtGuard()
  {
#if defined(ARDUINO_ARCH_ESP8266)
    if (sr_wdt_depth()++ == 0)
    {
      ESP.wdtDisable();
    }
#endif
  }

  ~srFlashWdtGuard()
  {
#if defined(ARDUINO_ARCH_ESP8266)
    if (--sr_wdt_depth() == 0)
    {
      ESP.wdtFeed();
      // явный аргумент обязателен: wdtEnable объявлена в двух перегрузках
      // (uint32_t и WDTO_t) и обе имеют значение по умолчанию, так что
      // вызов без аргументов неоднозначен. число не конвертируется в enum
      // неявно, поэтому перегрузка выбирается однозначно
      ESP.wdtEnable((uint32_t)0);
    }
#endif
  }

  srFlashWdtGuard(const srFlashWdtGuard &) = delete;
  srFlashWdtGuard &operator=(const srFlashWdtGuard &) = delete;
};
