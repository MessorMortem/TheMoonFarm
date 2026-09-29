#include "domain/FarmController.h"

#include <TimeLib.h>

#include "app/BoardConfig.h"
#include "app/ErrorLog.h"

namespace {
    portMUX_TYPE fanPulseMux = portMUX_INITIALIZER_UNLOCKED;
    volatile uint32_t intakeFanPulseCount = 0;
    volatile uint32_t exhaustFanPulseCount = 0;

    constexpr uint8_t soilSensorAdcResolutionBits = 12;
    constexpr uint16_t soilSensorAdcMaxValue = 4095;
    constexpr unsigned long soilSensorPowerOnDelayMs = 300UL;
    constexpr uint8_t soilSensorSampleCount = 10;
    constexpr unsigned long soilSensorSampleDelayMs = 20UL;
    constexpr unsigned long msPerSecond = 1000UL;

    constexpr float minPlausibleHumidityPercent = 0.0F;
    constexpr float maxPlausibleHumidityPercent = 100.0F;
    constexpr float minPlausibleTemperatureC = -10.0F;
    constexpr float maxPlausibleTemperatureC = 60.0F;

    constexpr float humidifierExpectedHumidityRisePercent = 1.5F;
    constexpr float humidifierUnexpectedHumidityDropPercent = 1.0F;
    constexpr float humidifierNoRiseSkipThresholdPercent = 95.0F;
    constexpr unsigned long humidifierWarmupMs = 90UL * 1000UL;
    constexpr unsigned long humidifierObservationWindowMs = 8UL * 60UL * 1000UL;

    // How long plant-area temperature/humidity must stay outside the configured control bounds before
    // the *OutOfRangePersistent error latches (short excursions are still visible in the history log via
    // ClimateRangeStatus, they just aren't error-worthy).
    constexpr unsigned long climateOutOfRangeErrorDelayMs = 60UL * 60UL * 1000UL;

    // A plant-sensor reading stays usable for control/diagnostics for this long after the last good
    // read. A DHT22 occasionally fails a single read; without this, every such blip would flip fans to
    // the safe baseline, cut the humidifier, and restart the "out of range for an hour" timers, so a
    // real persistent excursion could go unreported behind a flaky sensor.
    constexpr unsigned long plantReadingMaxAgeMs = 60UL * 1000UL;

    // Range-status thresholds (see FarmController::rangeStatus_): temperature is flagged the moment it
    // crosses a bound and released 0.3C inside it. Humidity is flagged only once it is 2% beyond a bound,
    // because the humidifier's own hysteresis control routinely dips slightly past `min` before reacting
    // - that is normal operation, not an excursion worth an event - and is released back at the bound.
    constexpr float temperatureRangeEnterMarginC = 0.0F;
    constexpr float temperatureRangeExitHysteresisC = 0.3F;
    constexpr float humidityRangeEnterMarginPercent = 2.0F;
    constexpr float humidityRangeExitHysteresisPercent = 0.0F;
    constexpr unsigned long fanNoRpmErrorDelayMs = 12UL * 1000UL;

    // Baseline duty while plant temperature is within target range, and the fallback whenever
    // temperature-driven control is enabled but the plant sensor is invalid/implausible - airflow
    // should never just freeze at a stale/zero duty because its inputs are bad.
    constexpr uint8_t safeVentilationDutyPercent = 30;

    // Proportional response outside the target range: more cooling airflow per degree above max,
    // less (but never below fanMinDutyPercent - see hardware note on fans never truly reaching 0 RPM
    // in AGENTS.md) per degree below min, since unwanted cooling is the concern there, not overheating.
    constexpr uint8_t fanMinDutyPercent = 10;
    constexpr uint8_t fanMaxDutyPercent = 100;
    constexpr float fanDutyPercentPerDegreeAboveMax = 15.0F;
    constexpr float fanDutyPercentPerDegreeBelowMin = 10.0F;

    // Independent watchdog on top of the watering pulse's own duration_s cutoff: if the pump is
    // ever continuously commanded on for longer than its configured pulse length plus this margin,
    // something is wrong (stuck relay, state-machine bug) - flooding risk, so latch an error and cut
    // power outside testing mode rather than trust the primary timer alone.
    constexpr unsigned long pumpOverrunSafetyMarginS = 10UL;
}

FarmController::FarmController(FarmState& farmState)
    : farm(farmState),
      intakeDht_(BoardConfig::dhtIntakePin),
      plantDht_(BoardConfig::dhtPlantPin) {
}

void FarmController::init() {
    initSensors_();
    initActuators_();
    initFans_();
}

void FarmController::loop() {
    const unsigned long now = millis();
    updateSensors_(now);
    updateClimateRange_(now);
    updateLampSchedule_();
    updateHumidityControl_(now);
    updateWateringControl_(now);
    updateActuators_();
    updateFanControlMode_(now);
    updateFans_(now);
    runDiagnostics_(now);
}

void FarmController::initSensors_() {
    pinMode(BoardConfig::soilSensorPowerEnablePin, OUTPUT);
    digitalWrite(BoardConfig::soilSensorPowerEnablePin, LOW);
    analogReadResolution(soilSensorAdcResolutionBits);
    analogSetPinAttenuation(BoardConfig::soilSensorAnalogPin, ADC_11db);

    intakeDht_.begin();
    plantDht_.begin();
}

void FarmController::initActuators_() {
    pinMode(BoardConfig::pumpRelayPin, OUTPUT);
    pinMode(BoardConfig::humidifierRelayPin, OUTPUT);
    pinMode(BoardConfig::lampRelayPin, OUTPUT);

    updateActuators_();
}

void FarmController::initFans_() {
    ledcSetup(
        BoardConfig::intakeFanPwmChannel,
        BoardConfig::fanPwmFrequencyHz,
        BoardConfig::fanPwmResolutionBits
    );
    ledcSetup(
        BoardConfig::exhaustFanPwmChannel,
        BoardConfig::fanPwmFrequencyHz,
        BoardConfig::fanPwmResolutionBits
    );
    ledcAttachPin(BoardConfig::fanIntakePwmPin, BoardConfig::intakeFanPwmChannel);
    ledcAttachPin(BoardConfig::fanExhaustPwmPin, BoardConfig::exhaustFanPwmChannel);

    pinMode(BoardConfig::fanIntakeTachPin, INPUT);
    pinMode(BoardConfig::fanExhaustTachPin, INPUT);

    attachInterrupt(digitalPinToInterrupt(BoardConfig::fanIntakeTachPin), handleIntakeTachInterrupt_, FALLING);
    attachInterrupt(digitalPinToInterrupt(BoardConfig::fanExhaustTachPin), handleExhaustTachInterrupt_, FALLING);

    setIntakeFanDuty_(farm.fanStatus.intakeDuty);
    setExhaustFanDuty_(farm.fanStatus.exhaustDuty);
}

void FarmController::updateSensors_(const unsigned long now) {
    updateSoilSensor_(now);

    if (now - lastSensorReadAt_ < sensorReadIntervalMs) {
        return;
    }

    lastSensorReadAt_ = now;
    readSensor_(nextSensorToRead_, now);
    nextSensorToRead_ = nextSensorToRead_ == SensorSlot::Intake ? SensorSlot::Plant : SensorSlot::Intake;
}

void FarmController::updateSoilSensor_(const unsigned long now) {
    const unsigned long pollIntervalMs = soilSensorPollIntervalMs_();
    if (pollIntervalMs == 0UL) {
        cancelSoilSensorRead_();
        farm.soilMoisture.isValid = false;
        return;
    }

    switch (soilReadPhase_) {
        case SoilReadPhase::Idle:
            if (
                farm.soilMoisture.lastSuccessfulReadAt == 0 ||
                now - lastSoilReadCompletedAt_ >= pollIntervalMs
            ) {
                startSoilSensorRead_();
            }
            return;

        case SoilReadPhase::Powering:
            if (now - soilReadPhaseStartedAt_ < soilSensorPowerOnDelayMs) {
                return;
            }

            soilReadPhase_ = SoilReadPhase::Sampling;
            soilReadPhaseStartedAt_ = now;
            lastSoilSampleAt_ = now - soilSensorSampleDelayMs;
            soilSampleAccumulator_ = 0;
            soilSamplesCollected_ = 0;
            recordSoilSensorSample_(now);
            return;

        case SoilReadPhase::Sampling:
            if (now - lastSoilSampleAt_ < soilSensorSampleDelayMs) {
                return;
            }

            recordSoilSensorSample_(now);
            return;
    }
}

void FarmController::updateActuators_() {
    const RelayState activeRelaysNow = activeRelays(farm);

    digitalWrite(BoardConfig::pumpRelayPin, relayLevel_(activeRelaysNow.pumpEnabled));
    digitalWrite(BoardConfig::humidifierRelayPin, relayLevel_(activeRelaysNow.humidifierEnabled));
    digitalWrite(BoardConfig::lampRelayPin, relayLevel_(activeRelaysNow.lampEnabled));
}

RelayState FarmController::activeRelays(const FarmState& farm) {
    RelayState result = farm.testingControl.modeEnabled ? farm.testingControl.relays : farm.relays;

    if (!farm.testingControl.modeEnabled) {
        if (!farm.climateTargets.humidityControlEnabled || hasBlockingHumidifierError(farm.errorLog)) {
            result.humidifierEnabled = false;
        }
        if (isErrorPresent(farm.errorLog, ErrorCode::WateringPumpOverrun)) {
            result.pumpEnabled = false;
        }
    }

    return result;
}

uint8_t FarmController::activeIntakeDuty(const FarmState& farm) {
    return farm.testingControl.modeEnabled ? farm.testingControl.intakeDuty : farm.fanStatus.intakeDuty;
}

uint8_t FarmController::activeExhaustDuty(const FarmState& farm) {
    return farm.testingControl.modeEnabled ? farm.testingControl.exhaustDuty : farm.fanStatus.exhaustDuty;
}

void FarmController::updateLampSchedule_() {
    // Time-of-day only - deliberately independent of sensor validity or any diagnostic error state.
    // The lamp isn't a safety concern the way the humidifier is, and it has nothing else to fall back
    // to: it must keep following its schedule regardless of what else on the board has failed.
    const uint16_t nowMinuteOfDay = static_cast<uint16_t>(hour() * 60 + minute());
    farm.relays.lampEnabled = isMinuteOfDayInSchedule_(
        nowMinuteOfDay,
        farm.lightSchedule.startMinuteOfDay,
        farm.lightSchedule.endMinuteOfDay
    );
}

bool FarmController::isMinuteOfDayInSchedule_(
    const uint16_t nowMinuteOfDay,
    const uint16_t startMinuteOfDay,
    const uint16_t endMinuteOfDay
) {
    if (startMinuteOfDay == endMinuteOfDay) {
        return false;
    }

    if (startMinuteOfDay < endMinuteOfDay) {
        return nowMinuteOfDay >= startMinuteOfDay && nowMinuteOfDay < endMinuteOfDay;
    }

    return nowMinuteOfDay >= startMinuteOfDay || nowMinuteOfDay < endMinuteOfDay;
}

bool FarmController::plantReadingUsable_(const unsigned long now) const {
    const ClimateState& plant = farm.plantClimate;
    return plant.lastSuccessfulReadAt != 0 &&
           now - plant.lastSuccessfulReadAt <= plantReadingMaxAgeMs &&
           !areClimateValuesImplausible_(plant);
}

int8_t FarmController::rangeStatus_(
    const int8_t previous,
    const float value,
    const float low,
    const float high,
    const float enterMargin,
    const float exitHysteresis
) {
    if (value < low - enterMargin) {
        return -1;
    }
    if (value > high + enterMargin) {
        return 1;
    }
    if (previous < 0 && value < low + exitHysteresis) {
        return -1;
    }
    if (previous > 0 && value > high - exitHysteresis) {
        return 1;
    }
    return 0;
}

void FarmController::updateClimateRange_(const unsigned long now) {
    ClimateRangeStatus& range = farm.plantRange;

    if (!plantReadingUsable_(now)) {
        range = ClimateRangeStatus{};
        return;
    }

    const ClimateTargets& targets = farm.climateTargets;
    range.temperature = targets.temperatureControlEnabled
        ? rangeStatus_(
              range.temperature,
              farm.plantClimate.temperature,
              static_cast<float>(targets.temperatureMinC),
              static_cast<float>(targets.temperatureMaxC),
              temperatureRangeEnterMarginC,
              temperatureRangeExitHysteresisC)
        : 0;
    range.humidity = targets.humidityControlEnabled
        ? rangeStatus_(
              range.humidity,
              farm.plantClimate.humidity,
              static_cast<float>(targets.humidityMinPercent),
              static_cast<float>(targets.humidityMaxPercent),
              humidityRangeEnterMarginPercent,
              humidityRangeExitHysteresisPercent)
        : 0;
}

void FarmController::updateHumidityControl_(const unsigned long now) {
    if (!farm.climateTargets.humidityControlEnabled) {
        farm.relays.humidifierEnabled = false;
        return;
    }

    if (!plantReadingUsable_(now)) {
        // Can't confirm the target is actually being met without valid plant-area feedback - default
        // to off, the safe side for an actuator already treated as potentially dangerous when
        // unsupervised (see updateHumidifierDiagnostics_ / "Fault Handling Policy" in AGENTS.md).
        farm.relays.humidifierEnabled = false;
        return;
    }

    // Hysteresis band using the last commanded state as memory: turn on below min, off above max,
    // hold steady in between so it doesn't chatter right at either threshold.
    const float plantHumidity = farm.plantClimate.humidity;
    if (farm.relays.humidifierEnabled) {
        if (plantHumidity >= static_cast<float>(farm.climateTargets.humidityMaxPercent)) {
            farm.relays.humidifierEnabled = false;
        }
    } else if (plantHumidity < static_cast<float>(farm.climateTargets.humidityMinPercent)) {
        farm.relays.humidifierEnabled = true;
    }
}

void FarmController::updateWateringControl_(const unsigned long now) {
    if (!farm.watering.enabled) {
        farm.relays.pumpEnabled = false;
        wateringPulseStartedAt_ = 0;
        soilDryStartedAt_ = 0;
        return;
    }

    if (wateringPulseStartedAt_ != 0) {
        const unsigned long durationMs = static_cast<unsigned long>(farm.watering.durationSeconds) * msPerSecond;
        if (now - wateringPulseStartedAt_ >= durationMs) {
            farm.relays.pumpEnabled = false;
            lastWateringCompletedAt_ = now;
            wateringPulseStartedAt_ = 0;
        }
        return;
    }

    if (farm.watering.durationSeconds == 0) {
        return;
    }

    if (shouldStartSoilTriggeredWatering_(now)) {
        // Reset the streak so a fresh dryTriggerDelaySeconds window is required before this can fire
        // again - the same self-limiting shape as the humidifier diagnostic's re-arm logic.
        soilDryStartedAt_ = 0;
        farm.relays.pumpEnabled = true;
        farm.wateringTrigger = WateringTrigger::SoilDry;
        wateringPulseStartedAt_ = now;
        return;
    }

    const unsigned long intervalMs = static_cast<unsigned long>(farm.watering.intervalMinutes) * 60UL * msPerSecond;
    if (lastWateringCompletedAt_ != 0 && now - lastWateringCompletedAt_ < intervalMs) {
        return;
    }

    farm.relays.pumpEnabled = true;
    farm.wateringTrigger = WateringTrigger::Schedule;
    wateringPulseStartedAt_ = now;
}

bool FarmController::shouldStartSoilTriggeredWatering_(const unsigned long now) {
    // Reactive safety trigger, independent of interval_min: the schedule is a baseline, this is "soil
    // is drier than expected before the next scheduled pulse" - it deliberately isn't gated on the
    // interval timer, only on the soil reading itself staying dry for a sustained window (debounces a
    // single noisy reading, see dryTriggerDelaySeconds).
    const bool soilReadableAndDry =
        farm.soilMoisture.isValid && farm.soilMoisture.raw >= farm.soilMoistureSettings.dryThresholdRaw;

    if (!soilReadableAndDry) {
        soilDryStartedAt_ = 0;
        return false;
    }

    if (soilDryStartedAt_ == 0) {
        soilDryStartedAt_ = now;
        return false;
    }

    return now - soilDryStartedAt_ >= soilSensorDryTriggerDelayMs_();
}

void FarmController::updateFanControlMode_(const unsigned long now) {
    // Manual duties are the baseline for both fans. While temperature control is enabled, the
    // algorithm overrides only the fan(s) it owns per FanClimateLayout; a fan it doesn't own is a
    // circulation fan (aimed at the plant) and keeps following its manual duty regardless.
    farm.fanStatus.intakeDuty = farm.manualFan.intakeDuty;
    farm.fanStatus.exhaustDuty = farm.manualFan.exhaustDuty;

    if (!farm.climateTargets.temperatureControlEnabled) {
        return;
    }

    uint8_t duty = safeVentilationDutyPercent;
    if (plantReadingUsable_(now)) {
        duty = computeTemperatureDrivenFanDuty_(
            farm.plantClimate.temperature,
            farm.climateTargets.temperatureMinC,
            farm.climateTargets.temperatureMaxC
        );
    }

    const FanClimateLayout layout = farm.fanControl.climateFans;
    if (layout != FanClimateLayout::ExhaustOnly) {
        farm.fanStatus.intakeDuty = duty;
    }
    if (layout != FanClimateLayout::IntakeOnly) {
        farm.fanStatus.exhaustDuty = duty;
    }
}

uint8_t FarmController::computeTemperatureDrivenFanDuty_(
    const float temperatureC,
    const uint8_t minC,
    const uint8_t maxC
) {
    if (temperatureC > static_cast<float>(maxC)) {
        const float excess = temperatureC - static_cast<float>(maxC);
        const float duty = safeVentilationDutyPercent + excess * fanDutyPercentPerDegreeAboveMax;
        return static_cast<uint8_t>(constrain(duty, safeVentilationDutyPercent, fanMaxDutyPercent));
    }

    if (temperatureC < static_cast<float>(minC)) {
        const float deficit = static_cast<float>(minC) - temperatureC;
        const float duty = safeVentilationDutyPercent - deficit * fanDutyPercentPerDegreeBelowMin;
        return static_cast<uint8_t>(constrain(duty, fanMinDutyPercent, safeVentilationDutyPercent));
    }

    return safeVentilationDutyPercent;
}

void FarmController::updateFans_(const unsigned long now) {
    const uint8_t intakeDuty = activeIntakeDuty(farm);
    const uint8_t exhaustDuty = activeExhaustDuty(farm);
    setIntakeFanDuty_(intakeDuty);
    setExhaustFanDuty_(exhaustDuty);

    if (now - lastFanSampleAt_ < BoardConfig::fanRpmSampleIntervalMs) {
        return;
    }

    lastFanSampleAt_ = now;

    uint32_t intakePulses = 0;
    uint32_t exhaustPulses = 0;

    portENTER_CRITICAL(&fanPulseMux);
    intakePulses = intakeFanPulseCount;
    exhaustPulses = exhaustFanPulseCount;
    intakeFanPulseCount = 0;
    exhaustFanPulseCount = 0;
    portEXIT_CRITICAL(&fanPulseMux);

    farm.fanStatus.intakeRpm = static_cast<uint16_t>((intakePulses * 60UL) / BoardConfig::fanPulsesPerRevolution);
    farm.fanStatus.exhaustRpm = static_cast<uint16_t>((exhaustPulses * 60UL) / BoardConfig::fanPulsesPerRevolution);
}

void FarmController::readSensor_(const SensorSlot sensorSlot, const unsigned long now) {
    Dht22* sensor = nullptr;
    ClimateState* climate = nullptr;

    switch (sensorSlot) {
        case SensorSlot::Intake:
            sensor = &intakeDht_;
            climate = &farm.intakeClimate;
            break;
        case SensorSlot::Plant:
            sensor = &plantDht_;
            climate = &farm.plantClimate;
            break;
    }

    if (sensor == nullptr || climate == nullptr) {
        return;
    }

    float humidity = NAN;
    float temperature = NAN;
    if (!sensor->read(humidity, temperature)) {
        humidity = NAN;
        temperature = NAN;
    }
    updateClimateState_(*climate, humidity, temperature, now);
}

void FarmController::updateClimateState_(
    ClimateState& climate,
    const float humidity,
    const float temperature,
    const unsigned long now
) const {
    climate.lastReadAt = now;

    if (isnan(humidity) || isnan(temperature)) {
        climate.isValid = false;
        return;
    }

    climate.humidity = humidity;
    climate.temperature = temperature;
    climate.lastSuccessfulReadAt = now;
    climate.isValid = true;
}

void FarmController::startSoilSensorRead_() {
    digitalWrite(BoardConfig::soilSensorPowerEnablePin, HIGH);
    soilReadPhase_ = SoilReadPhase::Powering;
    soilReadPhaseStartedAt_ = millis();
    soilSampleAccumulator_ = 0;
    soilSamplesCollected_ = 0;
}

void FarmController::recordSoilSensorSample_(const unsigned long now) {
    soilSampleAccumulator_ += static_cast<uint16_t>(analogRead(BoardConfig::soilSensorAnalogPin));
    soilSamplesCollected_++;
    lastSoilSampleAt_ = now;

    if (soilSamplesCollected_ >= soilSensorSampleCount) {
        completeSoilSensorRead_(now);
    }
}

void FarmController::completeSoilSensorRead_(const unsigned long now) {
    digitalWrite(BoardConfig::soilSensorPowerEnablePin, LOW);

    const uint16_t raw = static_cast<uint16_t>(soilSampleAccumulator_ / soilSamplesCollected_);
    farm.soilMoisture.raw = raw;
    farm.soilMoisture.moisturePercent = soilMoisturePercentFromRaw_(raw);
    farm.soilMoisture.isValid = true;
    farm.soilMoisture.lastReadAt = now;
    farm.soilMoisture.lastSuccessfulReadAt = now;

    lastSoilReadCompletedAt_ = now;
    soilReadPhase_ = SoilReadPhase::Idle;
    soilReadPhaseStartedAt_ = 0;
    soilSampleAccumulator_ = 0;
    soilSamplesCollected_ = 0;

    Serial.print(F("SOIL SENSOR RAW "));
    Serial.print(farm.soilMoisture.raw);
    Serial.print(F(" | MOISTURE ~ "));
    Serial.print(farm.soilMoisture.moisturePercent, 1);
    Serial.println(F("%"));
}

void FarmController::cancelSoilSensorRead_() {
    digitalWrite(BoardConfig::soilSensorPowerEnablePin, LOW);
    soilReadPhase_ = SoilReadPhase::Idle;
    soilReadPhaseStartedAt_ = 0;
    lastSoilSampleAt_ = 0;
    soilSampleAccumulator_ = 0;
    soilSamplesCollected_ = 0;
}

unsigned long FarmController::soilSensorPollIntervalMs_() const {
    return static_cast<unsigned long>(farm.soilMoistureSettings.pollIntervalSeconds) * msPerSecond;
}

unsigned long FarmController::soilSensorDryTriggerDelayMs_() const {
    return static_cast<unsigned long>(farm.soilMoistureSettings.dryTriggerDelaySeconds) * msPerSecond;
}

float FarmController::soilMoisturePercentFromRaw_(const uint16_t raw) {
    return constrain(
        100.0F - (static_cast<float>(raw) / static_cast<float>(soilSensorAdcMaxValue)) * 100.0F,
        0.0F,
        100.0F
    );
}

uint8_t FarmController::relayLevel_(const bool isEnabled) {
    return isEnabled ? BoardConfig::relayOnLevel : BoardConfig::relayOffLevel;
}

void FarmController::runDiagnostics_(const unsigned long now) {
    const uint8_t intakeDuty = activeIntakeDuty(farm);
    const uint8_t exhaustDuty = activeExhaustDuty(farm);
    const RelayState& relays = farm.testingControl.modeEnabled ? farm.testingControl.relays : farm.relays;
    const bool humidifierActive = relays.humidifierEnabled;

    updateSensorDiagnostics_(now);
    updateImplausibleSensorDiagnostics_(now);
    updateHumidifierDiagnostics_(now, humidifierActive);
    updateClimateRangeDiagnostics_(now);
    updateFanDiagnostics_(now, intakeDuty, exhaustDuty);
    updateWateringOverrunDiagnostics_(now, relays.pumpEnabled);
}

void FarmController::updateSensorDiagnostics_(const unsigned long now) {
    setDiagnosticErrorState_(ErrorCode::DhtIntakeReadFailed, !farm.intakeClimate.isValid);
    setDiagnosticErrorState_(ErrorCode::DhtPlantReadFailed, !farm.plantClimate.isValid);
}

void FarmController::updateImplausibleSensorDiagnostics_(const unsigned long now) {
    setDiagnosticErrorState_(ErrorCode::DhtIntakeImplausible, isClimateImplausible_(farm.intakeClimate));
    setDiagnosticErrorState_(ErrorCode::DhtPlantImplausible, isClimateImplausible_(farm.plantClimate));
}

void FarmController::updateHumidifierDiagnostics_(const unsigned long now, const bool humidifierActive) {
    const bool humidifierFaultLatched = isErrorPresent(farm.errorLog, ErrorCode::HumidifierUnderperformance);
    const bool hasRequiredSensors =
        farm.climateTargets.humidityControlEnabled &&
        farm.intakeClimate.isValid &&
        farm.plantClimate.isValid &&
        !isClimateImplausible_(farm.intakeClimate) &&
        !isClimateImplausible_(farm.plantClimate);

    if (!hasRequiredSensors || !humidifierActive || !isHumidityRisingExpected_(farm.intakeClimate.humidity)) {
        humidifierMonitorActive_ = false;
        return;
    }

    if (!humidifierMonitorActive_) {
        humidifierMonitorActive_ = true;
        humidifierMonitorStartedAt_ = now;
        humidifierBaselineHumidity_ = farm.intakeClimate.humidity;
        return;
    }

    if (humidifierFaultLatched) {
        return;
    }

    const unsigned long elapsed = now - humidifierMonitorStartedAt_;
    if (elapsed >= humidifierWarmupMs) {
        const float humidityDelta = farm.intakeClimate.humidity - humidifierBaselineHumidity_;
        if (humidityDelta <= -humidifierUnexpectedHumidityDropPercent) {
            setDiagnosticErrorState_(ErrorCode::HumidifierUnderperformance, true);
            humidifierMonitorStartedAt_ = now;
            humidifierBaselineHumidity_ = farm.intakeClimate.humidity;
            return;
        }
    }

    if (elapsed < humidifierWarmupMs + humidifierObservationWindowMs) {
        return;
    }

    const float humidityRise = farm.intakeClimate.humidity - humidifierBaselineHumidity_;
    const bool hasRise = humidityRise >= humidifierExpectedHumidityRisePercent;
    if (!hasRise) {
        setDiagnosticErrorState_(ErrorCode::HumidifierUnderperformance, true);
    }

    humidifierMonitorStartedAt_ = now;
    humidifierBaselineHumidity_ = farm.intakeClimate.humidity;
}

void FarmController::updateClimateRangeDiagnostics_(const unsigned long now) {
    updateRangeDiagnostic_(
        now,
        farm.plantRange.temperature,
        lowTempOutOfRangeStartedAt_,
        highTempOutOfRangeStartedAt_,
        ErrorCode::TemperatureLowOutOfRangePersistent,
        ErrorCode::TemperatureHighOutOfRangePersistent);
    updateRangeDiagnostic_(
        now,
        farm.plantRange.humidity,
        lowHumidityOutOfRangeStartedAt_,
        highHumidityOutOfRangeStartedAt_,
        ErrorCode::HumidityLowOutOfRangePersistent,
        ErrorCode::HumidityHighOutOfRangePersistent);
}

void FarmController::updateRangeDiagnostic_(
    const unsigned long now,
    const int8_t status,
    unsigned long& lowStartedAt,
    unsigned long& highStartedAt,
    const ErrorCode lowCode,
    const ErrorCode highCode
) {
    // status is 0 whenever the control loop is disabled or the plant reading isn't usable (see
    // updateClimateRange_), which correctly clears both errors and both timers.
    if (status == 0) {
        lowStartedAt = 0;
        highStartedAt = 0;
        setDiagnosticErrorState_(lowCode, false);
        setDiagnosticErrorState_(highCode, false);
        return;
    }

    unsigned long& startedAt = status < 0 ? lowStartedAt : highStartedAt;
    unsigned long& oppositeStartedAt = status < 0 ? highStartedAt : lowStartedAt;
    const ErrorCode code = status < 0 ? lowCode : highCode;
    const ErrorCode oppositeCode = status < 0 ? highCode : lowCode;

    if (startedAt == 0) {
        startedAt = now;
    }
    oppositeStartedAt = 0;
    setDiagnosticErrorState_(oppositeCode, false);

    // Only ever raises while still out of range: an error latched before a reboot stays latched instead
    // of being cleared and then having to wait out the whole delay again.
    if (now - startedAt >= climateOutOfRangeErrorDelayMs) {
        setDiagnosticErrorState_(code, true);
    }
}

void FarmController::updateFanDiagnostics_(const unsigned long now, const uint8_t intakeDuty, const uint8_t exhaustDuty) {
    (void) intakeDuty;
    (void) exhaustDuty;

    if (farm.fanStatus.intakeRpm == 0) {
        if (intakeFanNoRpmStartedAt_ == 0) {
            intakeFanNoRpmStartedAt_ = now;
        }
        setDiagnosticErrorState_(
            ErrorCode::FanIntakeCannotStop,
            now - intakeFanNoRpmStartedAt_ >= fanNoRpmErrorDelayMs);
    } else {
        intakeFanNoRpmStartedAt_ = 0;
        setDiagnosticErrorState_(ErrorCode::FanIntakeCannotStop, false);
    }

    if (farm.fanStatus.exhaustRpm == 0) {
        if (exhaustFanNoRpmStartedAt_ == 0) {
            exhaustFanNoRpmStartedAt_ = now;
        }
        setDiagnosticErrorState_(
            ErrorCode::FanExhaustCannotStop,
            now - exhaustFanNoRpmStartedAt_ >= fanNoRpmErrorDelayMs);
    } else {
        exhaustFanNoRpmStartedAt_ = 0;
        setDiagnosticErrorState_(ErrorCode::FanExhaustCannotStop, false);
    }
}

void FarmController::updateWateringOverrunDiagnostics_(const unsigned long now, const bool pumpCommandedOn) {
    if (farm.testingControl.modeEnabled) {
        // Testing mode is an explicit manual/service override (operator responsibility) - not subject
        // to the overrun cap, same as the humidifier interlock.
        pumpContinuousOnStartedAt_ = 0;
        return;
    }

    if (!pumpCommandedOn) {
        pumpContinuousOnStartedAt_ = 0;
        return;
    }

    if (pumpContinuousOnStartedAt_ == 0) {
        pumpContinuousOnStartedAt_ = now;
        return;
    }

    const unsigned long maxOnMs =
        (static_cast<unsigned long>(farm.watering.durationSeconds) + pumpOverrunSafetyMarginS) * msPerSecond;

    if (now - pumpContinuousOnStartedAt_ >= maxOnMs) {
        setDiagnosticErrorState_(ErrorCode::WateringPumpOverrun, true);
    }
}

void FarmController::setDiagnosticErrorState_(const ErrorCode code, const bool isActive) {
    ErrorLogState::Entry* entry = getErrorByCode(farm.errorLog, code);
    if (isActive) {
        if (entry == nullptr) {
            addError(farm.errorLog, code, true, static_cast<uint32_t>(now()));
        } else if (!entry->present) {
            entry->present = true;
        }
        return;
    }

    if (entry != nullptr && entry->present) {
        entry->present = false;
    }
}

bool FarmController::isClimateImplausible_(const ClimateState& climate) {
    return climate.isValid && areClimateValuesImplausible_(climate);
}

bool FarmController::areClimateValuesImplausible_(const ClimateState& climate) {
    return
        climate.humidity < minPlausibleHumidityPercent ||
        climate.humidity > maxPlausibleHumidityPercent ||
        climate.temperature < minPlausibleTemperatureC ||
        climate.temperature > maxPlausibleTemperatureC;
}

bool FarmController::isHumidityRisingExpected_(const float humidityPercent) {
    return humidityPercent < humidifierNoRiseSkipThresholdPercent;
}

void IRAM_ATTR FarmController::handleIntakeTachInterrupt_() {
    portENTER_CRITICAL_ISR(&fanPulseMux);
    intakeFanPulseCount++;
    portEXIT_CRITICAL_ISR(&fanPulseMux);
}

void IRAM_ATTR FarmController::handleExhaustTachInterrupt_() {
    portENTER_CRITICAL_ISR(&fanPulseMux);
    exhaustFanPulseCount++;
    portEXIT_CRITICAL_ISR(&fanPulseMux);
}

uint32_t FarmController::pwmTicksFromDuty_(uint8_t dutyPercent) {
    if (dutyPercent > 100) {
        dutyPercent = 100;
    }

    const uint8_t invertedDuty = static_cast<uint8_t>(100 - dutyPercent);
    const uint32_t maxDuty = (1UL << BoardConfig::fanPwmResolutionBits) - 1UL;
    uint32_t ticks = static_cast<uint32_t>(invertedDuty) * (maxDuty + 1UL);
    ticks = (ticks + 50UL) / 100UL;

    if (ticks > 0) {
        ticks -= 1UL;
    }

    if (ticks > maxDuty) {
        ticks = maxDuty;
    }

    return ticks;
}

void FarmController::setIntakeFanDuty_(uint8_t dutyPercent) {
    ledcWrite(BoardConfig::intakeFanPwmChannel, pwmTicksFromDuty_(dutyPercent));
}

void FarmController::setExhaustFanDuty_(uint8_t dutyPercent) {
    ledcWrite(BoardConfig::exhaustFanPwmChannel, pwmTicksFromDuty_(dutyPercent));
}
