#pragma once

#include "types.h"
#include "gyro_processor.h"

namespace remap_engine {

void init();

/// Reset toggle/turbo states (e.g. when switching profiles).
void resetState();

/// Build the 13-byte HidGamepadReport from DS4 input, gyro output, and active profile.
HidGamepadReport process(const Ds4State& ds4,
                         const gyro_processor::GyroOutput& gyro,
                         const ProfileConfig& profile,
                         uint32_t nowMs);

}  // namespace remap_engine
