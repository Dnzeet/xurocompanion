#pragma once

#include <Arduino.h>
#include <stdint.h>

// Logical DS4 button IDs used for remapping, gyro activation, and recenter
enum class Ds4Button : uint8_t {
    NONE = 0,
    CROSS,
    CIRCLE,
    SQUARE,
    TRIANGLE,
    L1,
    R1,
    L2_DIG,
    R2_DIG,
    SHARE,
    OPTIONS,
    L3,
    R3,
    PS,
    TOUCHPAD,
    DPAD_UP,
    DPAD_DOWN,
    DPAD_LEFT,
    DPAD_RIGHT,
    COUNT
};

enum class GyroMode : uint8_t {
    OFF = 0,
    RIGHT_STICK = 1,
    LEFT_STICK = 2,
    STEERING = 3
};

enum class RemapMode : uint8_t {
    NORMAL = 0,
    DISABLED = 1,
    TOGGLE = 2,
    TURBO = 3
};

enum class TouchpadMode : uint8_t {
    DISABLED = 0,
    BUTTON = 1,
    RIGHT_STICK = 2,
    LEFT_STICK = 3
};

enum class UiTheme : uint8_t {
    DEFAULT_DARK = 0,
    AMOLED_MONO = 1,
    SKY_LIGHT = 2
};

struct Ds4State {
    bool connected = false;
    uint32_t timestampUs = 0;

    // Sticks: -512 .. 511
    int16_t lx = 0;
    int16_t ly = 0;
    int16_t rx = 0;
    int16_t ry = 0;

    // Triggers: 0 .. 1023
    uint16_t l2 = 0;
    uint16_t r2 = 0;

    // D-pad bitmask (Bluepad32 DPAD_UP/DOWN/LEFT/RIGHT)
    uint8_t dpad = 0;

    // Standard buttons & misc buttons bitmasks from Bluepad32
    uint16_t buttons = 0;
    uint8_t miscButtons = 0;

    // Raw IMU values from Bluepad32
    int32_t gyro[3] = {0, 0, 0};
    int32_t accel[3] = {0, 0, 0};

    // Virtual mouse / touchpad delta
    int16_t touchDeltaX = 0;
    int16_t touchDeltaY = 0;
    bool touchClick = false;

    // Battery: 0 = unknown, 1..255
    uint8_t battery = 0;
};

// Packed 11-byte BLE HID Gamepad Input Report (Report ID 1)
struct __attribute__((packed)) HidGamepadReport {
    uint16_t buttons;  // 16 buttons
    uint8_t hat;       // 0..7 = N..NW, 8 = neutral
    int16_t x;         // Left stick X (-32767..32767)
    int16_t y;         // Left stick Y (-32767..32767)
    int16_t z;         // Right stick X (-32767..32767)
    int16_t rz;        // Right stick Y (-32767..32767)
    uint8_t rx;        // L2 trigger (0..255)
    uint8_t ry;        // R2 trigger (0..255)
};

static_assert(sizeof(HidGamepadReport) == 13, "HidGamepadReport must be 13 bytes");

struct GyroConfig {
    GyroMode mode = GyroMode::RIGHT_STICK;
    // Axis mapping: 0=none, 1=x(pitch), 2=y(yaw), 3=z(roll) -> mapped to output X/Y
    uint8_t axisX = 2;  // Yaw -> X
    uint8_t axisY = 1;  // Pitch -> Y
    float sensX = 1.5f;
    float sensY = 1.2f;
    float sensZ = 1.0f;
    bool invertX = false;
    bool invertY = false;
    bool invertZ = false;
    float deadzone = 0.03f;
    float smoothing = 0.35f;  // 0.0 = raw, 0.95 = heavy smoothing
    float curve = 1.3f;       // Response exponent (1.0 = linear)
    Ds4Button activationButton = Ds4Button::L2_DIG;
    Ds4Button recenterButton = Ds4Button::TOUCHPAD;
    float calOffset[3] = {0.0f, 0.0f, 0.0f};
};

struct RemapRule {
    Ds4Button src = Ds4Button::NONE;
    uint8_t dstButton = 0;  // 1..16 (0 = none)
    RemapMode mode = RemapMode::NORMAL;
    uint8_t turboHz = 12;
};

static constexpr size_t MAX_REMAP_RULES = 20;
static constexpr size_t MAX_PROFILES = 6;

struct ProfileConfig {
    uint8_t id = 0;
    char name[24] = "Default";
    GyroConfig gyro;
    float leftStickDeadzone = 0.08f;
    float rightStickDeadzone = 0.08f;
    TouchpadMode touchpadMode = TouchpadMode::BUTTON;
    uint8_t touchpadButton = 14;
    uint8_t remapCount = 0;
    RemapRule remaps[MAX_REMAP_RULES];
};

struct DeviceConfig {
    uint16_t schemaVersion = 1;
    uint8_t activeProfile = 0;
    uint8_t lightbarR = 0;
    uint8_t lightbarG = 64;
    uint8_t lightbarB = 255;
    uint8_t lightbarBrightness = 180;
    uint8_t displayBrightness = 200;
    UiTheme theme = UiTheme::DEFAULT_DARK;
    bool wifiStaMode = false;
    char apSsid[32] = "DS4-Bridge";
    char apPass[32] = "12345678";
    char staSsid[32] = "";
    char staPass[64] = "";
};
