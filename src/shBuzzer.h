#pragma once

#include <Arduino.h>
#include <Ticker.h>

// ==== shBuzzer class ===============================

class shBuzzer
{
private:
  Ticker buzzer;
  int8_t buzzer_pin = -1;
  uint8_t beep_count = 0;
  uint16_t error_freq = 500;
  uint32_t error_dur = 50;
  bool buzzer_state = false;
  uint16_t btn_beep_freq = 2500;
  uint32_t btn_beep_dur = 50;

public:
  shBuzzer();

  void setState(bool _state, int8_t _pin = -1);
  bool getState() const;
  void startBuzzer(uint8_t _num, uint16_t _freq = 500, uint32_t _dur = 50);
  void stopBuzzer();
  void beep();
  void btnBeep();
  void setBtnBeepData(uint16_t _freq, uint32_t _dur);
  uint8_t decBipCount();
};

// ===================================================

static shBuzzer bzr;

static void buzzerTick()
{
  bzr.beep();
  if (bzr.decBipCount() == 0)
  {
    bzr.stopBuzzer();
  }
}

// ===================================================

shBuzzer::shBuzzer() {}

void shBuzzer::setState(bool _state, int8_t _pin)
{
  buzzer_pin = _pin;
  buzzer_state = (buzzer_pin >= 0) ? _state : false;
}

bool shBuzzer::getState() const
{
  return (buzzer_state);
}

void shBuzzer::startBuzzer(uint8_t _num, uint16_t _freq, uint32_t _dur)
{
  error_freq = _freq;
  error_dur = _dur;
  buzzer.detach();
  if (buzzer_state && buzzer_pin >= 0)
  {
    beep_count = _num;
    buzzer.attach_ms(error_dur * 2, buzzerTick);
    buzzerTick();
  }
}

void shBuzzer::stopBuzzer()
{
  buzzer.detach();
}

void shBuzzer::beep()
{
  if (buzzer_state && buzzer_pin >= 0)
  {
    tone(buzzer_pin, error_freq, error_dur);
  }
  else
  {
    stopBuzzer();
  }
}

void shBuzzer::btnBeep()
{
  startBuzzer(1, btn_beep_freq, btn_beep_dur);
}

void shBuzzer::setBtnBeepData(uint16_t _freq, uint32_t _dur)
{
  btn_beep_freq = _freq;
  btn_beep_dur = _dur;
}

uint8_t shBuzzer::decBipCount()
{
  return (--beep_count);
}

// ===================================================
