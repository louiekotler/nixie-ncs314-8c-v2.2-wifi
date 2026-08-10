// NCS314-8C v2.2 shield pin assignments. See docs/hardware.md.

#pragma once

#include <Arduino.h>

constexpr uint8_t PIN_LED_BLUE = 3;
constexpr uint8_t PIN_LED_GREEN = 6;
constexpr uint8_t PIN_LED_RED = 9;

// LOW selects HV5222, HIGH (via internal pull-up) selects HV5122.
constexpr uint8_t PIN_HV5222_STRAP = 8;

constexpr uint8_t PIN_LE = 10;  // latch enable for the driver chain

constexpr uint8_t PIN_BUTTON_SET = A0;
constexpr uint8_t PIN_BUTTON_DOWN = A1;
constexpr uint8_t PIN_BUTTON_UP = A2;

constexpr uint8_t RTC_I2C_ADDRESS = 0x68;  // DS3231
