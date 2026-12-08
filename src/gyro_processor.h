#pragma once

#include "types.h"

namespace gyro_processor {

struct GyroOutput {
    float outX = 0.0f;  // Normalized -1.0 .. 1.0
    float outY = 0.0f;  // Normalized -1.0 .. 1.0
    bool active = false;
    float rawDegPerSec[3] = {0.0f, 0.0f, 0.0f};
    float steeringAngleDeg = 0.0f;
};

void init();

/// Start stationary gyro zero-offset calibration (collects ~120 samples).
void startCalibration();
bool isCalibrating();
float getCalibrationProgress();  // 0.0 .. 1.0

/// Reset steering/orientation integrator (e.g. on recenter button press).
void recenter();

/// Process latest DS4 IMU data using the active GyroConfig.
GyroOutput process(const Ds4State& state, GyroConfig& cfg, float dtSec);

}  // namespace gyro_processor
