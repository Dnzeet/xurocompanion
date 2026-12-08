#include "gyro_processor.h"
#include "ds4_input.h"
#include <cmath>

namespace gyro_processor {

namespace {

// Bluepad32 DS4 raw gyro scale (~16.4 LSB/(deg/s) for +/-2000 dps, or ~1024 units)
// Normalized scale factor to convert Bluepad32 gyro units to approximate deg/s
constexpr float GYRO_RAW_TO_DPS = 1.0f / 16.4f;
constexpr int CAL_TARGET_SAMPLES = 120;

bool s_calibrating = false;
int s_calCount = 0;
double s_calAccum[3] = {0.0, 0.0, 0.0};

float s_filt[3] = {0.0f, 0.0f, 0.0f};
float s_steeringAngle = 0.0f;
bool s_prevRecenter = false;

float applyDeadzoneAndCurve(float val, float deadzone, float curve) {
    float absVal = fabsf(val);
    if (absVal <= deadzone) return 0.0f;
    float norm = (absVal - deadzone) / (1.0f - deadzone);
    if (norm > 1.0f) norm = 1.0f;
    float curved = powf(norm, fmaxf(curve, 0.2f));
    return (val >= 0.0f) ? curved : -curved;
}

float pickAxis(uint8_t sel, const float axes[3]) {
    switch (sel) {
        case 1: return axes[0];
        case 2: return axes[1];
        case 3: return axes[2];
        default: return 0.0f;
    }
}

}  // namespace

void init() {
    s_calibrating = false;
    s_calCount = 0;
    s_filt[0] = s_filt[1] = s_filt[2] = 0.0f;
    s_steeringAngle = 0.0f;
}

void startCalibration() {
    s_calibrating = true;
    s_calCount = 0;
    s_calAccum[0] = s_calAccum[1] = s_calAccum[2] = 0.0;
}

bool isCalibrating() {
    return s_calibrating;
}

float getCalibrationProgress() {
    if (!s_calibrating) return 1.0f;
    return static_cast<float>(s_calCount) / static_cast<float>(CAL_TARGET_SAMPLES);
}

void recenter() {
    s_steeringAngle = 0.0f;
    s_filt[0] = s_filt[1] = s_filt[2] = 0.0f;
}

GyroOutput process(const Ds4State& state, GyroConfig& cfg, float dtSec) {
    GyroOutput out;
    if (!state.connected) return out;

    if (dtSec <= 0.0f || dtSec > 0.2f) dtSec = 0.01f;

    // Handle stationary calibration
    if (s_calibrating) {
        s_calAccum[0] += static_cast<double>(state.gyro[0]);
        s_calAccum[1] += static_cast<double>(state.gyro[1]);
        s_calAccum[2] += static_cast<double>(state.gyro[2]);
        s_calCount++;
        if (s_calCount >= CAL_TARGET_SAMPLES) {
            cfg.calOffset[0] = static_cast<float>(s_calAccum[0] / CAL_TARGET_SAMPLES);
            cfg.calOffset[1] = static_cast<float>(s_calAccum[1] / CAL_TARGET_SAMPLES);
            cfg.calOffset[2] = static_cast<float>(s_calAccum[2] / CAL_TARGET_SAMPLES);
            s_calibrating = false;
        }
        return out;
    }

    // Subtract calibration offset and convert to deg/s
    float dps[3];
    for (int i = 0; i < 3; ++i) {
        dps[i] = (static_cast<float>(state.gyro[i]) - cfg.calOffset[i]) * GYRO_RAW_TO_DPS;
        out.rawDegPerSec[i] = dps[i];
    }

    // Low-pass smoothing filter
    float alpha = constrain(1.0f - cfg.smoothing, 0.05f, 1.0f);
    for (int i = 0; i < 3; ++i) {
        s_filt[i] = s_filt[i] + alpha * (dps[i] - s_filt[i]);
    }

    // Recenter button edge detection
    bool recenterPressed = (cfg.recenterButton != Ds4Button::NONE) &&
                           ds4_input::isButtonPressed(state, cfg.recenterButton);
    if (recenterPressed && !s_prevRecenter) {
        recenter();
    }
    s_prevRecenter = recenterPressed;

    if (cfg.mode == GyroMode::OFF) {
        return out;
    }

    // Optional activation button gate
    bool gateOpen = (cfg.activationButton == Ds4Button::NONE) ||
                    ds4_input::isButtonPressed(state, cfg.activationButton);
    if (!gateOpen) {
        return out;
    }

    out.active = true;

    if (cfg.mode == GyroMode::STEERING) {
        // Complementary filter for roll/tilt steering angle (-45..+45 deg -> -1..+1)
        float ax = static_cast<float>(state.accel[0]);
        float ay = static_cast<float>(state.accel[1]);
        float az = static_cast<float>(state.accel[2]);
        float accelRollDeg = atan2f(ax, sqrtf(ay * ay + az * az)) * (180.0f / static_cast<float>(M_PI));
        float gyroRate = s_filt[2];  // Z roll rate
        s_steeringAngle = 0.96f * (s_steeringAngle + gyroRate * dtSec) + 0.04f * accelRollDeg;
        out.steeringAngleDeg = s_steeringAngle;

        float norm = constrain((s_steeringAngle / 45.0f) * cfg.sensX, -1.0f, 1.0f);
        if (cfg.invertX) norm = -norm;
        out.outX = applyDeadzoneAndCurve(norm, cfg.deadzone, cfg.curve);
        out.outY = 0.0f;
        return out;
    }

    // RIGHT_STICK or LEFT_STICK velocity-to-deflection mapping
    // Scale deg/s (~200 deg/s full deflection at sens 1.0)
    float scaled[3];
    scaled[0] = (s_filt[0] / 200.0f) * cfg.sensX * (cfg.invertX ? -1.0f : 1.0f);
    scaled[1] = (s_filt[1] / 200.0f) * cfg.sensY * (cfg.invertY ? -1.0f : 1.0f);
    scaled[2] = (s_filt[2] / 200.0f) * cfg.sensZ * (cfg.invertZ ? -1.0f : 1.0f);

    float rawX = constrain(pickAxis(cfg.axisX, scaled), -1.0f, 1.0f);
    float rawY = constrain(pickAxis(cfg.axisY, scaled), -1.0f, 1.0f);

    out.outX = applyDeadzoneAndCurve(rawX, cfg.deadzone, cfg.curve);
    out.outY = applyDeadzoneAndCurve(rawY, cfg.deadzone, cfg.curve);
    return out;
}

}  // namespace gyro_processor
