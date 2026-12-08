#pragma once

#include "types.h"

namespace ds4_input {

/// Initialize Bluepad32 host stack and register controller callbacks.
void init();

/// Poll Bluepad32 (must be called periodically, e.g. from input task).
/// Returns true if new controller data was received.
bool update();

/// Get the latest snapshot of the connected DS4 state.
void getState(Ds4State& out);

/// Returns true if a DS4 gamepad is currently connected.
bool isConnected();

/// Enable or disable Bluetooth pairing mode (new connections).
void setPairingMode(bool enabled);
bool isPairingMode();

/// Clear all stored Bluetooth link keys (for re-pairing).
void forgetKeys();

/// Set DS4 lightbar RGB color (scaled by brightness 0..255).
void setLightbar(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness = 255);

/// Trigger DS4 dual rumble motors.
void setRumble(uint8_t weak, uint8_t strong, uint16_t durationMs = 200);

/// Helper: check if a logical Ds4Button is currently pressed in Ds4State.
bool isButtonPressed(const Ds4State& state, Ds4Button btn);

/// Helper: convert Ds4Button enum to/from string name.
const char* buttonToName(Ds4Button btn);
Ds4Button nameToButton(const char* name);

}  // namespace ds4_input
