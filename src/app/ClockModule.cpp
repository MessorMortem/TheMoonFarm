#include "app/ClockModule.h"

#include <TimeLib.h>

#include "app/BoardConfig.h"
#include <RtcDS1302.h>

namespace {
    ThreeWire rtcWire(BoardConfig::clockIoPin, BoardConfig::clockSclkPin, BoardConfig::clockResetPin);
    RtcDS1302<ThreeWire> rtc(rtcWire);
}

ClockProbeResult ClockModule::probe() {
    ClockProbeResult result{};
    rtc.Begin();

    if (rtc.GetIsWriteProtected()) {
        rtc.SetIsWriteProtected(false);
        result.busResponsive = true;
    }

    if (!rtc.GetIsRunning()) {
        rtc.SetIsRunning(true);
        result.busResponsive = true;
    }

    if (!rtc.IsDateTimeValid()) {
        // Stopgap only, for a genuinely blank/uninitialized RTC (first-ever boot, dead backup battery) -
        // not a substitute for NtpSync. Once Wi-Fi connects, NtpSync overwrites this with real time.
        const RtcDateTime compiled(__DATE__, __TIME__);
        rtc.SetIsWriteProtected(false);
        rtc.SetDateTime(compiled);
        result.initializedFromBuildTime = true;
        result.busResponsive = true;
    }

    const RtcDateTime now = rtc.GetDateTime();
    result.timeValid = now.IsValid();

    if (!result.busResponsive && result.timeValid) {
        result.busResponsive = true;
    }

    if (!result.timeValid) {
        return result;
    }

    result.second = now.Second();
    result.minute = now.Minute();
    result.hour = now.Hour();
    result.day = now.Day();
    result.month = now.Month();
    result.year = static_cast<uint8_t>(now.Year() >= 2000 ? now.Year() - 2000 : now.Year());
    return result;
}

void ClockModule::setDateTime(
    const uint16_t year,
    const uint8_t month,
    const uint8_t day,
    const uint8_t hour,
    const uint8_t minute,
    const uint8_t second
) {
    rtc.SetIsWriteProtected(false);
    rtc.SetDateTime(RtcDateTime(year, month, day, hour, minute, second));
    setTime(hour, minute, second, day, month, year);
}
