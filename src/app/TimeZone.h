#pragma once

#include <stdint.h>

// The controller's whole clock (TimeLib `now()`, the DS1302 RTC, the LCD, error/history timestamps stored in flash)
// runs on *local* wall time, seeded by NtpSync with this fixed offset - no DST, hardcoded for the device's fixed
// location. The network API, however, promises real Unix (UTC) seconds, so every timestamp crossing that boundary is
// converted with the helpers below. Keep internal code on local time; convert only in NetworkApiServer.
namespace TimeZone {
constexpr int32_t localUtcOffsetSeconds = 3L * 3600L;

// Internal (local wall clock) seconds -> real Unix seconds. Values that are still tiny (clock never set, counting up
// from an arbitrary start) are passed through rather than wrapping below zero.
inline uint32_t localToUtc(const uint32_t localSeconds) {
    return localSeconds > static_cast<uint32_t>(localUtcOffsetSeconds) ? localSeconds - localUtcOffsetSeconds : localSeconds;
}

// Real Unix seconds (e.g. a client's `since_unix`) -> internal local seconds.
inline uint32_t utcToLocal(const uint32_t utcSeconds) {
    return utcSeconds == 0 ? 0 : utcSeconds + localUtcOffsetSeconds;
}
}  // namespace TimeZone
