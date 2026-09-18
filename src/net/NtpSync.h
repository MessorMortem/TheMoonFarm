#ifndef THEMOONFARM_NTPSYNC_H
#define THEMOONFARM_NTPSYNC_H

#include <Arduino.h>

#include "app/AppState.h"

// Keeps the wall clock accurate over the network, since the physical DS1302's build-time seed
// (ClockModule::probe()'s fallback) is only a stopgap for a genuinely blank RTC - not something to
// rely on for real accuracy. Non-blocking state machine, matching WifiProvisioning/NetworkApiServer's
// style: notifyConnected() kicks off a sync attempt on each fresh Wi-Fi connect, loop() drives
// retry-with-backoff on failure and periodic re-sync afterward. Raises ErrorCode::NtpSyncFailed in the
// error log if a whole retry cycle is exhausted without success, and clears it on the next success.
class NtpSync {
public:
    explicit NtpSync(FarmState& farmState);

    void notifyConnected();
    void loop();

private:
    enum class State : uint8_t {
        Idle,
        Waiting,
        Cooldown,
    };

    void beginAttempt_();
    void handleSyncCompleted_();
    void handleAttemptTimedOut_();

    FarmState& farm_;
    State state_ = State::Idle;
    uint8_t attempt_ = 0;
    unsigned long stateEnteredAt_ = 0;
    unsigned long cooldownDurationMs_ = 0;
};

#endif //THEMOONFARM_NTPSYNC_H
