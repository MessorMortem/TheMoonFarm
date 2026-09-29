#include "app/HistoryRecorder.h"

#include <TimeLib.h>
#include <math.h>
#include <string.h>

#include "app/ErrorLog.h"
#include "domain/FarmController.h"

namespace {
int absDiff(const int a, const int b) {
    return a > b ? a - b : b - a;
}

uint8_t rangeCode(const int8_t status) {
    return status < 0 ? 1 : (status > 0 ? 2 : 0);
}
}

HistoryRecorder::HistoryRecorder(const FarmState& farmState, HistoryStore& historyStore)
    : farm_(farmState),
      store_(historyStore) {
}

void HistoryRecorder::init(const uint8_t resetReason) {
    resetReason_ = resetReason;
    bootPending_ = true;

    lastErrorMask_ = presentErrorMask_(farm_);
    lastTesting_ = farm_.testingControl.modeEnabled;
    lastPump_ = farm_.relays.pumpEnabled;
    lastTempRange_ = farm_.plantRange.temperature;
    lastHumidityRange_ = farm_.plantRange.humidity;
    lastConfig_ = configSnapshot_(farm_);
}

void HistoryRecorder::loop() {
    if (!store_.ready()) {
        return;
    }

    const unsigned long nowMs = millis();
    if (nowMs - lastTickAt_ < tickIntervalMs) {
        return;
    }
    lastTickAt_ = nowMs;

    const uint32_t timestamp = static_cast<uint32_t>(::now());
    if (timestamp < History::minValidUnixTime) {
        return;
    }

    if (bootPending_) {
        bootPending_ = false;
        logEvent_(
            timestamp,
            History::EventKind::Boot,
            resetReason_,
            static_cast<uint8_t>(lastErrorMask_ & 0xFFU),
            static_cast<uint8_t>(lastErrorMask_ >> 8));
        logEventWithConfig_(timestamp, lastConfig_);
    }

    detectEvents_(timestamp);
    maybeLogSample_(timestamp, nowMs);
}

uint16_t HistoryRecorder::presentErrorMask_(const FarmState& farm) {
    uint16_t mask = 0;
    for (uint8_t i = 0; i < farm.errorLog.count; ++i) {
        const ErrorLogState::Entry& entry = farm.errorLog.entries[i];
        const uint8_t code = static_cast<uint8_t>(entry.code);
        if (entry.present && code > 0 && code < 16) {
            mask |= static_cast<uint16_t>(1U << code);
        }
    }
    return mask;
}

HistoryRecorder::ConfigSnapshot HistoryRecorder::configSnapshot_(const FarmState& farm) {
    ConfigSnapshot snapshot{};
    snapshot.values[0] = farm.climateTargets.temperatureControlEnabled ? 1 : 0;
    snapshot.values[1] = farm.climateTargets.temperatureMinC;
    snapshot.values[2] = farm.climateTargets.temperatureMaxC;
    snapshot.values[3] = farm.climateTargets.humidityControlEnabled ? 1 : 0;
    snapshot.values[4] = farm.climateTargets.humidityMinPercent;
    snapshot.values[5] = farm.climateTargets.humidityMaxPercent;
    snapshot.values[6] = static_cast<uint8_t>(farm.fanControl.climateFans);
    return snapshot;
}

int16_t HistoryRecorder::toTenths_(const float value) {
    return static_cast<int16_t>(lroundf(value * 10.0F));
}

void HistoryRecorder::logEvent_(
    const uint32_t timestamp,
    const History::EventKind kind,
    const uint8_t d0,
    const uint8_t d1,
    const uint8_t d2
) {
    History::Record record;
    memset(record.raw, 0, sizeof(record.raw));
    record.event.ts = timestamp;
    record.event.type = static_cast<uint8_t>(History::RecordType::Event);
    record.event.kind = static_cast<uint8_t>(kind);
    record.event.data[0] = d0;
    record.event.data[1] = d1;
    record.event.data[2] = d2;
    store_.append(record);
}

void HistoryRecorder::logEventWithConfig_(const uint32_t timestamp, const ConfigSnapshot& config) {
    History::Record record;
    memset(record.raw, 0, sizeof(record.raw));
    record.event.ts = timestamp;
    record.event.type = static_cast<uint8_t>(History::RecordType::Event);
    record.event.kind = static_cast<uint8_t>(History::EventKind::Config);
    memcpy(record.event.data, config.values, sizeof(config.values));
    store_.append(record);
}

void HistoryRecorder::detectEvents_(const uint32_t timestamp) {
    const uint16_t errorMask = presentErrorMask_(farm_);
    if (errorMask != lastErrorMask_) {
        for (uint8_t code = 1; code < 16; ++code) {
            const bool was = (lastErrorMask_ >> code) & 1U;
            const bool is = (errorMask >> code) & 1U;
            if (was != is) {
                logEvent_(timestamp, is ? History::EventKind::ErrorRaised : History::EventKind::ErrorCleared, code);
            }
        }
        lastErrorMask_ = errorMask;
    }

    if (farm_.testingControl.modeEnabled != lastTesting_) {
        lastTesting_ = farm_.testingControl.modeEnabled;
        logEvent_(timestamp, History::EventKind::TestingMode, lastTesting_ ? 1 : 0);
    }

    // Algorithmic pump target (not the testing-mode override), so a watering pulse is logged as such even
    // if it happens while someone is in a testing screen.
    if (farm_.relays.pumpEnabled != lastPump_) {
        lastPump_ = farm_.relays.pumpEnabled;
        if (lastPump_) {
            logEvent_(timestamp, History::EventKind::WateringStarted, static_cast<uint8_t>(farm_.wateringTrigger));
        } else {
            logEvent_(timestamp, History::EventKind::WateringEnded);
        }
    }

    if (farm_.plantRange.temperature != lastTempRange_) {
        lastTempRange_ = farm_.plantRange.temperature;
        const int16_t value = toTenths_(farm_.plantClimate.temperature);
        logEvent_(
            timestamp,
            History::EventKind::TempRange,
            rangeCode(lastTempRange_),
            static_cast<uint8_t>(value & 0xFF),
            static_cast<uint8_t>((value >> 8) & 0xFF));
    }

    if (farm_.plantRange.humidity != lastHumidityRange_) {
        lastHumidityRange_ = farm_.plantRange.humidity;
        const int16_t value = toTenths_(farm_.plantClimate.humidity);
        logEvent_(
            timestamp,
            History::EventKind::HumidityRange,
            rangeCode(lastHumidityRange_),
            static_cast<uint8_t>(value & 0xFF),
            static_cast<uint8_t>((value >> 8) & 0xFF));
    }

    const ConfigSnapshot config = configSnapshot_(farm_);
    if (memcmp(&config, &lastConfig_, sizeof(config)) != 0) {
        lastConfig_ = config;
        logEventWithConfig_(timestamp, config);
    }
}

History::SampleRecord HistoryRecorder::buildSample_(const uint32_t timestamp) const {
    using namespace History;

    const RelayState relays = FarmController::activeRelays(farm_);

    uint16_t flags = 0;
    if (relays.pumpEnabled) flags |= SampleFlag::pumpActive;
    if (relays.humidifierEnabled) flags |= SampleFlag::humidifierActive;
    if (relays.lampEnabled) flags |= SampleFlag::lampActive;
    if (farm_.intakeClimate.isValid) flags |= SampleFlag::intakeValid;
    if (farm_.plantClimate.isValid) flags |= SampleFlag::plantValid;
    if (farm_.soilMoisture.isValid) flags |= SampleFlag::soilValid;
    if (farm_.testingControl.modeEnabled) flags |= SampleFlag::testingMode;
    if (farm_.plantRange.temperature < 0) flags |= SampleFlag::tempLow;
    if (farm_.plantRange.temperature > 0) flags |= SampleFlag::tempHigh;
    if (farm_.plantRange.humidity < 0) flags |= SampleFlag::humidityLow;
    if (farm_.plantRange.humidity > 0) flags |= SampleFlag::humidityHigh;
    if (farm_.climateTargets.temperatureControlEnabled) flags |= SampleFlag::tempControlEnabled;
    if (farm_.climateTargets.humidityControlEnabled) flags |= SampleFlag::humidityControlEnabled;
    if (presentErrorMask_(farm_) != 0) flags |= SampleFlag::errorPresent;

    SampleRecord sample{};
    sample.ts = timestamp;
    sample.type = static_cast<uint8_t>(RecordType::Sample);
    sample.flags = flags;
    // Invalid sensors still hold their last good values in FarmState; store zeros instead so a stale
    // number never reads as a measurement (the validity flags say which fields mean anything).
    if (farm_.intakeClimate.isValid) {
        sample.intakeTempX10 = toTenths_(farm_.intakeClimate.temperature);
        sample.intakeHumX10 = static_cast<uint16_t>(toTenths_(farm_.intakeClimate.humidity));
    }
    if (farm_.plantClimate.isValid) {
        sample.plantTempX10 = toTenths_(farm_.plantClimate.temperature);
        sample.plantHumX10 = static_cast<uint16_t>(toTenths_(farm_.plantClimate.humidity));
    }
    if (farm_.soilMoisture.isValid) {
        sample.soilRaw = farm_.soilMoisture.raw;
    }
    sample.intakeDuty = FarmController::activeIntakeDuty(farm_);
    sample.exhaustDuty = FarmController::activeExhaustDuty(farm_);
    sample.intakeRpm = farm_.fanStatus.intakeRpm;
    sample.exhaustRpm = farm_.fanStatus.exhaustRpm;
    return sample;
}

void HistoryRecorder::maybeLogSample_(const uint32_t timestamp, const unsigned long nowMs) {
    History::SampleRecord sample = buildSample_(timestamp);

    bool shouldLog = !haveLastSample_;
    if (haveLastSample_) {
        const unsigned long sinceLast = nowMs - lastSampleAt_;
        const bool incident = (sample.flags & (History::SampleFlag::rangeMask | History::SampleFlag::errorPresent)) != 0;

        const bool discreteChanged = sample.flags != lastSample_.flags;
        const bool analogChanged =
            absDiff(sample.intakeTempX10, lastSample_.intakeTempX10) >= tempDeltaX10 ||
            absDiff(sample.plantTempX10, lastSample_.plantTempX10) >= tempDeltaX10 ||
            absDiff(sample.intakeHumX10, lastSample_.intakeHumX10) >= humidityDeltaX10 ||
            absDiff(sample.plantHumX10, lastSample_.plantHumX10) >= humidityDeltaX10 ||
            absDiff(sample.soilRaw, lastSample_.soilRaw) >= soilDeltaRaw ||
            absDiff(sample.intakeDuty, lastSample_.intakeDuty) >= dutyDelta ||
            absDiff(sample.exhaustDuty, lastSample_.exhaustDuty) >= dutyDelta;

        const unsigned long analogGap = incident ? incidentAnalogGapMs : normalAnalogGapMs;
        const unsigned long heartbeat = incident ? incidentHeartbeatMs : normalHeartbeatMs;

        shouldLog =
            (discreteChanged && sinceLast >= minDiscreteGapMs) ||
            (analogChanged && sinceLast >= analogGap) ||
            sinceLast >= heartbeat;
    }

    if (!shouldLog) {
        return;
    }

    History::Record record;
    memcpy(record.raw, &sample, sizeof(sample));
    store_.append(record);

    lastSample_ = sample;
    haveLastSample_ = true;
    lastSampleAt_ = nowMs;
}
