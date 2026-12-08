#pragma once

#include "types.h"

namespace hid_output {

using RumbleCallback = void (*)(uint8_t weak, uint8_t strong);

/// Initialize BLE HID over GATT (HOGP) on Bluepad32's BTstack instance.
/// Must be called AFTER ds4_input::init() (BP32.setup).
void init();

/// Register optional callback when Android/host sends HID output report (rumble).
void setRumbleCallback(RumbleCallback cb);

/// Queue a new 13-byte HID Gamepad report to send to the connected Android host.
/// Non-blocking; respects BTstack can-send-now flow control.
void sendReport(const HidGamepadReport& report);

/// Update the BLE Battery Service level (0..100%).
void setBatteryLevel(uint8_t percent);

/// Enable/disable BLE advertising (when not connected).
void setAdvertising(bool enabled);

/// Returns true if an Android/BLE host is currently connected and subscribed.
bool isConnected();

/// Returns measured report rate in Hz.
uint16_t getReportRateHz();

}  // namespace hid_output
