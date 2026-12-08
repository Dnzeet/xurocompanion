#pragma once

#include "types.h"
#include "gyro_processor.h"

namespace ui {

void init();
void showSplash();
void update(const Ds4State& ds4,
            const gyro_processor::GyroOutput& gyro,
            bool bleConnected,
            uint16_t hidRateHz);

}  // namespace ui
