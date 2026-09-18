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

    // The single place that applies a new wall-clock time: writes it to the physical RTC AND seeds
    // TimeLib's in-RAM clock, so callers (TimeSetScreen, NtpSync) never need to do both themselves and
    // can't accidentally update one without the other.
    static void setDateTime(uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute, uint8_t second);
};

#endif //THEMOONFARM_CLOCKMODULE_H
