#include <Arduino.h>
#include "types.h"
#include "power.h"
#include "profile_store.h"
#include "ds4_input.h"
#include "gyro_processor.h"
#include "hid_output.h"
#include "remap_engine.h"
#include "web_server.h"
#include "ui.h"

namespace {

// Shared snapshot for UI & WebSocket telemetry (written by inputTask, read by loop/uiTask)
Ds4State s_latestDs4;
gyro_processor::GyroOutput s_latestGyro;
HidGamepadReport s_latestHid;
portMUX_TYPE s_snapMux = portMUX_INITIALIZER_UNLOCKED;

void onHostRumble(uint8_t weak, uint8_t strong) {
    ds4_input::setRumble(weak, strong, 200);
}

void inputTask(void* param) {
    (void)param;
    uint32_t lastUs = micros();
    bool prevCalibrating = false;

    for (;;) {
        uint32_t nowUs = micros();
        float dtSec = static_cast<float>(nowUs - lastUs) * 1e-6f;
        lastUs = nowUs;

        ds4_input::update();

        Ds4State ds4;
        ds4_input::getState(ds4);

        ProfileConfig& prof = profile_store::getActiveProfile();
        bool calNow = gyro_processor::isCalibrating();
        gyro_processor::GyroOutput gyro = gyro_processor::process(ds4, prof.gyro, dtSec);
        if (prevCalibrating && !gyro_processor::isCalibrating()) {
            profile_store::save();
        }
        prevCalibrating = calNow;

        HidGamepadReport rep = remap_engine::process(ds4, gyro, prof, millis());
        hid_output::sendReport(rep);

        if (ds4.connected) {
            hid_output::setBatteryLevel(static_cast<uint8_t>((ds4.battery * 100) / 255));
        }

        portENTER_CRITICAL(&s_snapMux);
        s_latestDs4 = ds4;
        s_latestGyro = gyro;
        s_latestHid = rep;
        portEXIT_CRITICAL(&s_snapMux);

        // ~125 Hz in Play Mode; slightly relaxed ~80 Hz when Wi-Fi Config Mode is active
        vTaskDelay(pdMS_TO_TICKS(web_server::isRunning() ? 12 : 8));
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    power::init();
    profile_store::init();
    web_server::initStorage();

    ui::init();
    ui::showSplash();

    const auto& dev = profile_store::getDeviceConfig();
    ds4_input::init();
    ds4_input::setLightbar(dev.lightbarR, dev.lightbarG, dev.lightbarB, dev.lightbarBrightness);

    hid_output::init();
    hid_output::setRumbleCallback(onHostRumble);

    gyro_processor::init();
    remap_engine::init();

    // High-priority input -> gyro -> HID task on Core 1
    xTaskCreatePinnedToCore(inputTask, "input_task", 6144, nullptr, 3, nullptr, 1);
}

void loop() {
    Ds4State ds4;
    gyro_processor::GyroOutput gyro;
    HidGamepadReport hid;

    portENTER_CRITICAL(&s_snapMux);
    ds4 = s_latestDs4;
    gyro = s_latestGyro;
    hid = s_latestHid;
    portEXIT_CRITICAL(&s_snapMux);

    bool bleConn = hid_output::isConnected();
    uint16_t rateHz = hid_output::getReportRateHz();

    ui::update(ds4, gyro, bleConn, rateHz);

    if (web_server::isRunning()) {
        auto bat = power::getCachedBattery();
        web_server::LiveTelemetry t;
        t.ds4 = ds4;
        t.gyro = gyro;
        t.hid = hid;
        t.bleConnected = bleConn;
        t.hidRateHz = rateHz;
        t.freeHeap = ESP.getFreeHeap();
        t.batteryMv = bat.millivolts;
        t.batteryPct = bat.percent;
        web_server::broadcastTelemetry(t);
    }

    delay(20);
}
