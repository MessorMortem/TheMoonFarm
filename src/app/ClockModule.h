#ifndef THEMOONFARM_CLOCKMODULE_H
#define THEMOONFARM_CLOCKMODULE_H

#include <Arduino.h>

struct ClockProbeResult {
    bool busResponsive = false;
    bool timeValid = false;
    bool initializedFromBuildTime = false;
    uint8_t second = 0;
    uint8_t minute = 0;
    uint8_t hour = 0;
    uint8_t day = 0;
    uint8_t month = 0;
    uint8_t year = 0;
};

class ClockModule {
public:
    static ClockProbeResult probe();
};

#endif //THEMOONFARM_CLOCKMODULE_H
