#pragma once

#include <stdint.h>

namespace power {

static constexpr int PIN_BTN_TOP = 35;
static constexpr int PIN_BTN_BOT = 0;
static constexpr int PIN_BAT_EN = 14;
static constexpr int PIN_BAT_ADC = 34;
static constexpr int PIN_TFT_BL = 4;

struct BatteryInfo {
    uint16_t millivolts = 0;
    uint8_t percent = 0;
    bool valid = false;  // true if > 2800 mV
};

void init();

/// Measure TTGO battery: pulls BAT_EN HIGH only during measurement.
BatteryInfo readBattery();
BatteryInfo getCachedBattery();

/// Set TFT backlight brightness (0..255).
void setBacklight(uint8_t brightness);

/// Execute clean power-off sequence and enter deep sleep (wake on GPIO35 LOW).
void enterDeepSleep(void (*beforeSleepDisplayOff)());

}  // namespace power
