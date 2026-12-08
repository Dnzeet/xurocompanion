#include "power.h"
#include <Arduino.h>
#include <esp_sleep.h>

namespace power {

namespace {

constexpr int BL_PWM_CH = 0;
BatteryInfo s_cached;
uint32_t s_lastReadMs = 0;

uint8_t mvToPercent(uint16_t mv) {
    if (mv >= 4200) return 100;
    if (mv <= 3300) return 0;
    return static_cast<uint8_t>(((mv - 3300) * 100) / 900);
}

}  // namespace

void init() {
    pinMode(PIN_BTN_TOP, INPUT);
    pinMode(PIN_BTN_BOT, INPUT_PULLUP);
    pinMode(PIN_BAT_EN, OUTPUT);
    digitalWrite(PIN_BAT_EN, LOW);

    analogReadResolution(12);
    analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db);

    ledcSetup(BL_PWM_CH, 5000, 8);
    ledcAttachPin(PIN_TFT_BL, BL_PWM_CH);
    setBacklight(200);

    // If woken from deep sleep by GPIO35, wait until the waking press is released
    // so it is never counted as an accidental UI click.
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
        uint32_t t0 = millis();
        while (digitalRead(PIN_BTN_TOP) == LOW && millis() - t0 < 1500) {
            delay(10);
        }
        delay(30);
    }

    readBattery();
}

BatteryInfo readBattery() {
    digitalWrite(PIN_BAT_EN, HIGH);
    delayMicroseconds(500);
    uint32_t sumMv = 0;
    for (int i = 0; i < 4; ++i) {
        sumMv += analogReadMilliVolts(PIN_BAT_ADC);
    }
    digitalWrite(PIN_BAT_EN, LOW);

    uint16_t mv = static_cast<uint16_t>((sumMv / 4) * 2);
    BatteryInfo info;
    info.millivolts = mv;
    info.valid = (mv > 2800);
    info.percent = info.valid ? mvToPercent(mv) : 0;

    s_cached = info;
    s_lastReadMs = millis();
    return info;
}

BatteryInfo getCachedBattery() {
    if (millis() - s_lastReadMs > 5000) {
        return readBattery();
    }
    return s_cached;
}

void setBacklight(uint8_t brightness) {
    ledcWrite(BL_PWM_CH, brightness);
}

void enterDeepSleep(void (*beforeSleepDisplayOff)()) {
    // Wait for button release
    while (digitalRead(PIN_BTN_TOP) == LOW || digitalRead(PIN_BTN_BOT) == LOW) {
        delay(10);
    }
    delay(80);

    setBacklight(0);
    digitalWrite(PIN_TFT_BL, LOW);
    if (beforeSleepDisplayOff) {
        beforeSleepDisplayOff();
    }
    delay(120);

    esp_sleep_enable_ext0_wakeup(GPIO_NUM_35, 0);
    esp_deep_sleep_start();
}

}  // namespace power
