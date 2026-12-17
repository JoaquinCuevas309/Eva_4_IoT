#pragma once
#include <Arduino.h>

class TeeLog : public Print {
public:
  size_t write(uint8_t c) override { return Serial.write(c); }
  size_t write(const uint8_t* buf, size_t n) override { return Serial.write(buf, n); }
};

TeeLog Log;
