#include "remap_engine.h"
#include "ds4_input.h"
#include <cmath>
#include <cstring>

namespace remap_engine {

namespace {

bool s_toggleState[static_cast<size_t>(Ds4Button::COUNT)] = {false};
bool s_prevPressed[static_cast<size_t>(Ds4Button::COUNT)] = {false};

// Default 1:1 DS4 -> HID button index (1..16, 0 = not a button)
uint8_t defaultHidButton(Ds4Button btn) {
    switch (btn) {
        case Ds4Button::CROSS:    return 1;
        case Ds4Button::CIRCLE:   return 2;
        case Ds4Button::SQUARE:   return 3;
        case Ds4Button::TRIANGLE: return 4;
        case Ds4Button::L1:       return 5;
        case Ds4Button::R1:       return 6;
        case Ds4Button::L2_DIG:   return 7;
        case Ds4Button::R2_DIG:   return 8;
        case Ds4Button::SHARE:    return 9;
        case Ds4Button::OPTIONS:  return 10;
        case Ds4Button::L3:       return 11;
        case Ds4Button::R3:       return 12;
        case Ds4Button::PS:       return 13;
        case Ds4Button::TOUCHPAD: return 14;
        default:                  return 0;
    }
}

uint8_t dpadToHat(uint8_t dpad) {
    bool up = (dpad & 0x01) != 0;
    bool down = (dpad & 0x02) != 0;
    bool right = (dpad & 0x04) != 0;
    bool left = (dpad & 0x08) != 0;
    if (up && right) return 1;
    if (down && right) return 3;
    if (down && left) return 5;
    if (up && left) return 7;
    if (up) return 0;
    if (right) return 2;
    if (down) return 4;
    if (left) return 6;
    return 8;  // Neutral
}

float applyStickDeadzone(int16_t raw, float deadzone) {
    float norm = static_cast<float>(raw) / 512.0f;
    float absVal = fabsf(norm);
    if (absVal <= deadzone) return 0.0f;
    float scaled = (absVal - deadzone) / (1.0f - deadzone);
    scaled = constrain(scaled, 0.0f, 1.0f);
    return (norm >= 0.0f) ? scaled : -scaled;
}

int16_t floatToHidAxis(float v) {
    float clamped = constrain(v, -1.0f, 1.0f);
    return static_cast<int16_t>(clamped * 32767.0f);
}

}  // namespace

void init() {
    resetState();
}

void resetState() {
    memset(s_toggleState, 0, sizeof(s_toggleState));
    memset(s_prevPressed, 0, sizeof(s_prevPressed));
}

HidGamepadReport process(const Ds4State& ds4,
                         const gyro_processor::GyroOutput& gyro,
                         const ProfileConfig& profile,
                         uint32_t nowMs) {
    HidGamepadReport rep{};
    rep.hat = 8;

    if (!ds4.connected) {
        return rep;
    }

    // 1. Sticks with deadzone
    float lx = applyStickDeadzone(ds4.lx, profile.leftStickDeadzone);
    float ly = applyStickDeadzone(ds4.ly, profile.leftStickDeadzone);
    float rx = applyStickDeadzone(ds4.rx, profile.rightStickDeadzone);
    float ry = applyStickDeadzone(ds4.ry, profile.rightStickDeadzone);

    // 2. Touchpad optional stick mapping
    if (profile.touchpadMode == TouchpadMode::RIGHT_STICK) {
        rx = constrain(rx + static_cast<float>(ds4.touchDeltaX) / 40.0f, -1.0f, 1.0f);
        ry = constrain(ry + static_cast<float>(ds4.touchDeltaY) / 40.0f, -1.0f, 1.0f);
    } else if (profile.touchpadMode == TouchpadMode::LEFT_STICK) {
        lx = constrain(lx + static_cast<float>(ds4.touchDeltaX) / 40.0f, -1.0f, 1.0f);
        ly = constrain(ly + static_cast<float>(ds4.touchDeltaY) / 40.0f, -1.0f, 1.0f);
    }

    // 3. Mix Gyro Output into target stick/axis
    if (gyro.active) {
        switch (profile.gyro.mode) {
            case GyroMode::RIGHT_STICK:
                rx = constrain(rx + gyro.outX, -1.0f, 1.0f);
                ry = constrain(ry + gyro.outY, -1.0f, 1.0f);
                break;
            case GyroMode::LEFT_STICK:
            case GyroMode::STEERING:
                lx = constrain(lx + gyro.outX, -1.0f, 1.0f);
                ly = constrain(ly + gyro.outY, -1.0f, 1.0f);
                break;
            case GyroMode::OFF:
            default:
                break;
        }
    }

    rep.x = floatToHidAxis(lx);
    rep.y = floatToHidAxis(ly);
    rep.z = floatToHidAxis(rx);
    rep.rz = floatToHidAxis(ry);

    // 4. Analog triggers (0..1023 -> 0..255)
    rep.rx = static_cast<uint8_t>(constrain(ds4.l2 >> 2, 0, 255));
    rep.ry = static_cast<uint8_t>(constrain(ds4.r2 >> 2, 0, 255));

    // 5. D-Pad -> Hat Switch
    rep.hat = dpadToHat(ds4.dpad);

    // 6. Buttons: track overrides from remap rules
    bool overridden[static_cast<size_t>(Ds4Button::COUNT)] = {false};

    for (uint8_t i = 0; i < profile.remapCount && i < MAX_REMAP_RULES; ++i) {
        const RemapRule& rule = profile.remaps[i];
        uint8_t srcIdx = static_cast<uint8_t>(rule.src);
        if (srcIdx == 0 || srcIdx >= static_cast<uint8_t>(Ds4Button::COUNT)) continue;

        overridden[srcIdx] = true;
        bool pressed = ds4_input::isButtonPressed(ds4, rule.src);

        if (rule.mode == RemapMode::DISABLED || rule.dstButton == 0 || rule.dstButton > 16) {
            s_prevPressed[srcIdx] = pressed;
            continue;
        }

        bool activeOut = false;
        if (rule.mode == RemapMode::NORMAL) {
            activeOut = pressed;
        } else if (rule.mode == RemapMode::TOGGLE) {
            if (pressed && !s_prevPressed[srcIdx]) {
                s_toggleState[srcIdx] = !s_toggleState[srcIdx];
            }
            activeOut = s_toggleState[srcIdx];
        } else if (rule.mode == RemapMode::TURBO) {
            if (pressed) {
                uint32_t periodMs = 1000 / max<uint8_t>(rule.turboHz, 1);
                activeOut = ((nowMs % periodMs) < (periodMs / 2));
            }
        }
        s_prevPressed[srcIdx] = pressed;

        if (activeOut) {
            rep.buttons |= (1U << (rule.dstButton - 1));
        }
    }

    // Default 1:1 passthrough for un-overridden buttons
    for (uint8_t i = 1; i < static_cast<uint8_t>(Ds4Button::COUNT); ++i) {
        if (overridden[i]) continue;
        auto btn = static_cast<Ds4Button>(i);
        if (btn == Ds4Button::TOUCHPAD && profile.touchpadMode != TouchpadMode::BUTTON) continue;
        uint8_t hidBtn = (btn == Ds4Button::TOUCHPAD) ? profile.touchpadButton : defaultHidButton(btn);
        if (hidBtn >= 1 && hidBtn <= 16 && ds4_input::isButtonPressed(ds4, btn)) {
            rep.buttons |= (1U << (hidBtn - 1));
        }
    }

    return rep;
}

}  // namespace remap_engine
