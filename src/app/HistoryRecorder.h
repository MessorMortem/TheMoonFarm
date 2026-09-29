#ifndef THEMOONFARM_HISTORYRECORDER_H
#define THEMOONFARM_HISTORYRECORDER_H

#include <Arduino.h>

#include "app/AppState.h"
#include "app/HistoryStore.h"

// Decides *what* goes into the history log and *when*; HistoryStore only knows how to persist it.
// Purely an observer of FarmState (never writes to it), polled from the main loop.
//
// Two kinds of records:
//  - Events: discrete transitions (boot, error raised/cleared, testing mode, watering start/end, plant
//    temperature/humidity leaving or re-entering its control range, control-target changes). Detected by
//    diffing state each tick rather than hooking every writer, so changes from the LCD, the network API,
//    NtpSync or the controller itself are all caught the same way.
//  - Samples: full telemetry snapshots at an *adaptive* rate - the log only grows as fast as the box
//    actually changes. A sample is written when a discrete value flips (relay, validity, range flag),
//    when an analog value moves noticeably since the last sample, or as a slow heartbeat. While anything
//    is abnormal (out of range / an error present) the thresholds tighten so incidents are captured in
//    detail, then relax again afterwards.
//
// Nothing is logged until the wall clock is set (see History::minValidUnixTime): a record with a bogus
// timestamp would sort into the wrong place forever.
class HistoryRecorder {
public:
    HistoryRecorder(const FarmState& farmState, HistoryStore& historyStore);

    // Call once after settings are loaded; snapshots current state as the baseline and queues the boot event.
    void init(uint8_t resetReason);
    void loop();

private:
    struct ConfigSnapshot {
        uint8_t values[7];
    };

    static constexpr unsigned long tickIntervalMs = 1000UL;
    static constexpr unsigned long minDiscreteGapMs = 2000UL;
    static constexpr unsigned long normalAnalogGapMs = 30UL * 1000UL;
    static constexpr unsigned long normalHeartbeatMs = 5UL * 60UL * 1000UL;
    static constexpr unsigned long incidentAnalogGapMs = 10UL * 1000UL;
    static constexpr unsigned long incidentHeartbeatMs = 60UL * 1000UL;

    // Change thresholds (in the record's own units) for an analog-driven sample.
    static constexpr int tempDeltaX10 = 5;   // 0.5 C
    static constexpr int humidityDeltaX10 = 20; // 2 %RH
    static constexpr int soilDeltaRaw = 50;
    static constexpr int dutyDelta = 5;

    static uint16_t presentErrorMask_(const FarmState& farm);
    static ConfigSnapshot configSnapshot_(const FarmState& farm);
    static int16_t toTenths_(float value);

    History::SampleRecord buildSample_(uint32_t timestamp) const;
    void logEvent_(uint32_t timestamp, History::EventKind kind, uint8_t d0 = 0, uint8_t d1 = 0, uint8_t d2 = 0);
    void logEventWithConfig_(uint32_t timestamp, const ConfigSnapshot& config);
    void detectEvents_(uint32_t timestamp);
    void maybeLogSample_(uint32_t timestamp, unsigned long nowMs);

    const FarmState& farm_;
    HistoryStore& store_;

    bool bootPending_ = false;
    uint8_t resetReason_ = 0;
    unsigned long lastTickAt_ = 0;

    uint16_t lastErrorMask_ = 0;
    bool lastTesting_ = false;
    bool lastPump_ = false;
    int8_t lastTempRange_ = 0;
    int8_t lastHumidityRange_ = 0;
    ConfigSnapshot lastConfig_{};

    bool haveLastSample_ = false;
    History::SampleRecord lastSample_{};
    unsigned long lastSampleAt_ = 0;
};

#endif //THEMOONFARM_HISTORYRECORDER_H
