#pragma once

#include "types.h"
#include "gyro_processor.h"

namespace web_server {

struct LiveTelemetry {
    Ds4State ds4;
    gyro_processor::GyroOutput gyro;
    HidGamepadReport hid;
    bool bleConnected = false;
    uint16_t hidRateHz = 0;
    uint32_t freeHeap = 0;
    uint16_t batteryMv = 0;
    uint8_t batteryPct = 0;
};

/// Mount LittleFS (call once at boot).
bool initStorage();

/// Start Wi-Fi AP (or STA) and HTTP/WebSocket server.
void start();

/// Stop HTTP/WebSocket server and turn Wi-Fi OFF.
void stop();

bool isRunning();
String getIpString();
String getSsidString();

/// Broadcast live telemetry over WebSocket (~20 Hz when clients are connected).
void broadcastTelemetry(const LiveTelemetry& t);

}  // namespace web_server
