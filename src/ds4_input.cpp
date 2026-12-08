#include "ds4_input.h"
#include <Bluepad32.h>
#include <cstring>

namespace ds4_input {

namespace {

ControllerPtr s_gamepad = nullptr;
ControllerPtr s_touchMouse = nullptr;
Ds4State s_state;
portMUX_TYPE s_stateMux = portMUX_INITIALIZER_UNLOCKED;

bool s_pairingMode = false;
uint8_t s_ledR = 0;
uint8_t s_ledG = 64;
uint8_t s_ledB = 255;
uint8_t s_ledBright = 180;
bool s_ledDirty = false;

void applyLightbarInternal() {
    if (!s_gamepad || !s_gamepad->isConnected()) return;
    uint8_t r = (uint16_t(s_ledR) * s_ledBright) / 255;
    uint8_t g = (uint16_t(s_ledG) * s_ledBright) / 255;
    uint8_t b = (uint16_t(s_ledB) * s_ledBright) / 255;
    s_gamepad->setColorLED(r, g, b);
    s_ledDirty = false;
}

void onConnectedController(ControllerPtr ctl) {
    if (!ctl) return;
    if (ctl->isGamepad() && s_gamepad == nullptr) {
        s_gamepad = ctl;
        s_ledDirty = true;
        // Disable open pairing once a controller connects
        if (s_pairingMode) {
            s_pairingMode = false;
            BP32.enableNewBluetoothConnections(false);
        }
        portENTER_CRITICAL(&s_stateMux);
        s_state.connected = true;
        portEXIT_CRITICAL(&s_stateMux);
    } else if (ctl->isMouse() && s_touchMouse == nullptr) {
        // Bluepad32 exposes DS4 touchpad movement as a virtual mouse device
        s_touchMouse = ctl;
    }
}

void onDisconnectedController(ControllerPtr ctl) {
    if (!ctl) return;
    if (ctl == s_gamepad) {
        s_gamepad = nullptr;
        portENTER_CRITICAL(&s_stateMux);
        s_state = Ds4State{};
        portEXIT_CRITICAL(&s_stateMux);
    } else if (ctl == s_touchMouse) {
        s_touchMouse = nullptr;
    }
}

}  // namespace

void init() {
    BP32.enableVirtualDevice(true);
    BP32.setup(&onConnectedController, &onDisconnectedController);
    BP32.enableNewBluetoothConnections(false);
}

bool update() {
    bool updated = BP32.update();

    if (s_gamepad && s_gamepad->isConnected()) {
        if (s_ledDirty) {
            applyLightbarInternal();
        }

        Ds4State next;
        next.connected = true;
        next.timestampUs = micros();
        next.lx = static_cast<int16_t>(s_gamepad->axisX());
        next.ly = static_cast<int16_t>(s_gamepad->axisY());
        next.rx = static_cast<int16_t>(s_gamepad->axisRX());
        next.ry = static_cast<int16_t>(s_gamepad->axisRY());
        next.l2 = static_cast<uint16_t>(constrain(s_gamepad->brake(), 0, 1023));
        next.r2 = static_cast<uint16_t>(constrain(s_gamepad->throttle(), 0, 1023));
        next.dpad = static_cast<uint8_t>(s_gamepad->dpad());
        next.buttons = static_cast<uint16_t>(s_gamepad->buttons());
        next.miscButtons = static_cast<uint8_t>(s_gamepad->miscButtons());

        next.gyro[0] = s_gamepad->gyroX();
        next.gyro[1] = s_gamepad->gyroY();
        next.gyro[2] = s_gamepad->gyroZ();
        next.accel[0] = s_gamepad->accelX();
        next.accel[1] = s_gamepad->accelY();
        next.accel[2] = s_gamepad->accelZ();
        next.battery = s_gamepad->battery();

        if (s_touchMouse && s_touchMouse->isConnected()) {
            next.touchDeltaX = static_cast<int16_t>(s_touchMouse->deltaX());
            next.touchDeltaY = static_cast<int16_t>(s_touchMouse->deltaY());
            next.touchClick = (s_touchMouse->buttons() & BUTTON_A) != 0;
        } else {
            next.touchClick = (next.miscButtons & MISC_BUTTON_CAPTURE) != 0;
        }

        portENTER_CRITICAL(&s_stateMux);
        s_state = next;
        portEXIT_CRITICAL(&s_stateMux);
    }

    return updated;
}

void getState(Ds4State& out) {
    portENTER_CRITICAL(&s_stateMux);
    out = s_state;
    portEXIT_CRITICAL(&s_stateMux);
}

bool isConnected() {
    return s_gamepad && s_gamepad->isConnected();
}

void setPairingMode(bool enabled) {
    s_pairingMode = enabled;
    BP32.enableNewBluetoothConnections(enabled);
}

bool isPairingMode() {
    return s_pairingMode;
}

void forgetKeys() {
    BP32.forgetBluetoothKeys();
}

void setLightbar(uint8_t r, uint8_t g, uint8_t b, uint8_t brightness) {
    s_ledR = r;
    s_ledG = g;
    s_ledB = b;
    s_ledBright = brightness;
    s_ledDirty = true;
}

void setRumble(uint8_t weak, uint8_t strong, uint16_t durationMs) {
    if (s_gamepad && s_gamepad->isConnected()) {
        s_gamepad->playDualRumble(0, durationMs, weak, strong);
    }
}

bool isButtonPressed(const Ds4State& s, Ds4Button btn) {
    switch (btn) {
        case Ds4Button::CROSS:      return (s.buttons & BUTTON_A) != 0;
        case Ds4Button::CIRCLE:     return (s.buttons & BUTTON_B) != 0;
        case Ds4Button::SQUARE:     return (s.buttons & BUTTON_X) != 0;
        case Ds4Button::TRIANGLE:   return (s.buttons & BUTTON_Y) != 0;
        case Ds4Button::L1:         return (s.buttons & BUTTON_SHOULDER_L) != 0;
        case Ds4Button::R1:         return (s.buttons & BUTTON_SHOULDER_R) != 0;
        case Ds4Button::L2_DIG:     return (s.buttons & BUTTON_TRIGGER_L) != 0 || s.l2 > 128;
        case Ds4Button::R2_DIG:     return (s.buttons & BUTTON_TRIGGER_R) != 0 || s.r2 > 128;
        case Ds4Button::L3:         return (s.buttons & BUTTON_THUMB_L) != 0;
        case Ds4Button::R3:         return (s.buttons & BUTTON_THUMB_R) != 0;
        case Ds4Button::SHARE:      return (s.miscButtons & MISC_BUTTON_SELECT) != 0;
        case Ds4Button::OPTIONS:    return (s.miscButtons & MISC_BUTTON_START) != 0;
        case Ds4Button::PS_HOME:    return (s.miscButtons & MISC_BUTTON_SYSTEM) != 0;
        case Ds4Button::TOUCHPAD:   return s.touchClick;
        case Ds4Button::DPAD_UP:    return (s.dpad & DPAD_UP) != 0;
        case Ds4Button::DPAD_DOWN:  return (s.dpad & DPAD_DOWN) != 0;
        case Ds4Button::DPAD_LEFT:  return (s.dpad & DPAD_LEFT) != 0;
        case Ds4Button::DPAD_RIGHT: return (s.dpad & DPAD_RIGHT) != 0;
        default:                    return false;
    }
}

const char* buttonToName(Ds4Button btn) {
    switch (btn) {
        case Ds4Button::NONE:       return "NONE";
        case Ds4Button::CROSS:      return "CROSS";
        case Ds4Button::CIRCLE:     return "CIRCLE";
        case Ds4Button::SQUARE:     return "SQUARE";
        case Ds4Button::TRIANGLE:   return "TRIANGLE";
        case Ds4Button::L1:         return "L1";
        case Ds4Button::R1:         return "R1";
        case Ds4Button::L2_DIG:     return "L2";
        case Ds4Button::R2_DIG:     return "R2";
        case Ds4Button::SHARE:      return "SHARE";
        case Ds4Button::OPTIONS:    return "OPTIONS";
        case Ds4Button::L3:         return "L3";
        case Ds4Button::R3:         return "R3";
        case Ds4Button::PS_HOME:    return "PS";
        case Ds4Button::TOUCHPAD:   return "TOUCHPAD";
        case Ds4Button::DPAD_UP:    return "DPAD_UP";
        case Ds4Button::DPAD_DOWN:  return "DPAD_DOWN";
        case Ds4Button::DPAD_LEFT:  return "DPAD_LEFT";
        case Ds4Button::DPAD_RIGHT: return "DPAD_RIGHT";
        default:                    return "NONE";
    }
}

Ds4Button nameToButton(const char* name) {
    if (!name) return Ds4Button::NONE;
    for (uint8_t i = 0; i < static_cast<uint8_t>(Ds4Button::COUNT); ++i) {
        auto b = static_cast<Ds4Button>(i);
        if (strcasecmp(name, buttonToName(b)) == 0) return b;
    }
    return Ds4Button::NONE;
}

}  // namespace ds4_input
