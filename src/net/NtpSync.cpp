#include "net/NtpSync.h"

#include <TimeLib.h>
#include <esp_sntp.h>
#include <time.h>

#include "app/ClockModule.h"
#include "app/ErrorLog.h"
#include "app/TimeZone.h"

namespace {
constexpr long gmtOffsetSec = TimeZone::localUtcOffsetSeconds;
constexpr int daylightOffsetSec = 0;
constexpr const char* ntpServer1 = "pool.ntp.org";
constexpr const char* ntpServer2 = "time.google.com";
constexpr const char* ntpServer3 = "time.cloudflare.com";

constexpr uint8_t maxAttemptsPerCycle = 5;
constexpr unsigned long attemptTimeoutMs = 8000UL;
constexpr unsigned long retryBackoffBaseMs = 5000UL;
constexpr unsigned long periodicResyncIntervalMs = 24UL * 60UL * 60UL * 1000UL;
constexpr unsigned long failedCycleCooldownMs = 60UL * 60UL * 1000UL;
}

NtpSync::NtpSync(FarmState& farmState)
    : farm_(farmState) {
}

void NtpSync::notifyConnected() {
    attempt_ = 0;
    beginAttempt_();
}

void NtpSync::loop() {
    switch (state_) {
        case State::Idle:
            break;

        case State::Waiting:
            if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
                handleSyncCompleted_();
            } else if (millis() - stateEnteredAt_ >= attemptTimeoutMs) {
                handleAttemptTimedOut_();
            }
            break;

        case State::Cooldown:
            if (millis() - stateEnteredAt_ >= cooldownDurationMs_) {
                beginAttempt_();
            }
            break;
    }
}

void NtpSync::beginAttempt_() {
    configTime(gmtOffsetSec, daylightOffsetSec, ntpServer1, ntpServer2, ntpServer3);
    stateEnteredAt_ = millis();
    state_ = State::Waiting;
}

void NtpSync::handleSyncCompleted_() {
    time_t nowSeconds;
    time(&nowSeconds);
    struct tm localTime{};
    localtime_r(&nowSeconds, &localTime);

    ClockModule::setDateTime(
        static_cast<uint16_t>(localTime.tm_year + 1900),
        static_cast<uint8_t>(localTime.tm_mon + 1),
        static_cast<uint8_t>(localTime.tm_mday),
        static_cast<uint8_t>(localTime.tm_hour),
        static_cast<uint8_t>(localTime.tm_min),
        static_cast<uint8_t>(localTime.tm_sec)
    );

    clearErrorPresentFlag(farm_.errorLog, ErrorCode::NtpSyncFailed);

    attempt_ = 0;
    cooldownDurationMs_ = periodicResyncIntervalMs;
    stateEnteredAt_ = millis();
    state_ = State::Cooldown;
}

void NtpSync::handleAttemptTimedOut_() {
    attempt_++;

    if (attempt_ < maxAttemptsPerCycle) {
        cooldownDurationMs_ = retryBackoffBaseMs * attempt_;
    } else {
        raiseError(farm_.errorLog, ErrorCode::NtpSyncFailed, static_cast<uint32_t>(now()));
        attempt_ = 0;
        cooldownDurationMs_ = failedCycleCooldownMs;
    }

    stateEnteredAt_ = millis();
    state_ = State::Cooldown;
}
