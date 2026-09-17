#include "domain/FarmController.h"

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

    constexpr unsigned long temperatureOutOfRangeErrorDelayMs = 60UL * 60UL * 1000UL;
    constexpr unsigned long fanNoRpmErrorDelayMs = 12UL * 1000UL;
}

FarmController::FarmController(FarmState& farmState)
    : farm(farmState),
      intakeDht_(BoardConfig::dhtIntakePin, DHT22),
      plantDht_(BoardConfig::dhtPlantPin, DHT22) {
}

void FarmController::init() {
    initSensors_();
    initActuators_();
    initFans_();
}

void FarmController::loop() {
    const unsigned long now = millis();
    updateSensors_(now);
    updateActuators_();
    updateFanControlMode_();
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
    const RelayState& sourceRelays = farm.testingControl.modeEnabled ? farm.testingControl.relays : farm.relays;

    bool humidifierEnabled = sourceRelays.humidifierEnabled;
    if (!farm.testingControl.modeEnabled) {
        if (!farm.climateTargets.humidityControlEnabled || hasBlockingHumidifierError(farm.errorLog)) {
            humidifierEnabled = false;
        }
    }

    digitalWrite(BoardConfig::pumpRelayPin, relayLevel_(sourceRelays.pumpEnabled));
    digitalWrite(BoardConfig::humidifierRelayPin, relayLevel_(humidifierEnabled));
    digitalWrite(BoardConfig::lampRelayPin, relayLevel_(sourceRelays.lampEnabled));
}

void FarmController::updateFanControlMode_() {
    if (farm.climateTargets.temperatureControlEnabled) {
        // Algorithmic temperature-driven fan duty is not implemented yet; farm.fanStatus.*Duty is left as-is.
        return;
    }

    farm.fanStatus.intakeDuty = farm.manualFan.intakeDuty;
    farm.fanStatus.exhaustDuty = farm.manualFan.exhaustDuty;
}

void FarmController::updateFans_(const unsigned long now) {
    const uint8_t intakeDuty = farm.testingControl.modeEnabled ? farm.testingControl.intakeDuty : farm.fanStatus.intakeDuty;
    const uint8_t exhaustDuty = farm.testingControl.modeEnabled ? farm.testingControl.exhaustDuty : farm.fanStatus.exhaustDuty;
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
    DHT* sensor = nullptr;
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

    const float humidity = sensor->readHumidity();
    const float temperature = sensor->readTemperature();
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
    const uint8_t intakeDuty = farm.testingControl.modeEnabled ? farm.testingControl.intakeDuty : farm.fanStatus.intakeDuty;
    const uint8_t exhaustDuty = farm.testingControl.modeEnabled ? farm.testingControl.exhaustDuty : farm.fanStatus.exhaustDuty;
    const RelayState& relays = farm.testingControl.modeEnabled ? farm.testingControl.relays : farm.relays;
    const bool humidifierActive = relays.humidifierEnabled;

    updateSensorDiagnostics_(now);
    updateImplausibleSensorDiagnostics_(now);
    updateHumidifierDiagnostics_(now, humidifierActive);
    updateTemperatureDiagnostics_(now);
    updateFanDiagnostics_(now, intakeDuty, exhaustDuty);
}

void FarmController::updateSensorDiagnostics_(const unsigned long now) {
    setDiagnosticErrorState_(ErrorCode::DhtIntakeReadFailed, !farm.intakeClimate.isValid, now);
    setDiagnosticErrorState_(ErrorCode::DhtPlantReadFailed, !farm.plantClimate.isValid, now);
}

void FarmController::updateImplausibleSensorDiagnostics_(const unsigned long now) {
    setDiagnosticErrorState_(
        ErrorCode::DhtIntakeImplausible,
        isClimateImplausible_(farm.intakeClimate),
        now
    );
    setDiagnosticErrorState_(
        ErrorCode::DhtPlantImplausible,
        isClimateImplausible_(farm.plantClimate),
        now
    );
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
        if (humidifierFaultLatched) {
            return;
        }
        return;
    }

    if (humidifierFaultLatched) {
        return;
    }

    const unsigned long elapsed = now - humidifierMonitorStartedAt_;
    if (elapsed >= humidifierWarmupMs) {
        const float humidityDelta = farm.intakeClimate.humidity - humidifierBaselineHumidity_;
        if (humidityDelta <= -humidifierUnexpectedHumidityDropPercent) {
            setDiagnosticErrorState_(ErrorCode::HumidifierUnderperformance, true, now);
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
        setDiagnosticErrorState_(ErrorCode::HumidifierUnderperformance, true, now);
    }

    humidifierMonitorStartedAt_ = now;
    humidifierBaselineHumidity_ = farm.intakeClimate.humidity;
}

void FarmController::updateTemperatureDiagnostics_(const unsigned long now) {
    if (!farm.climateTargets.temperatureControlEnabled || !farm.plantClimate.isValid || isClimateImplausible_(farm.plantClimate)) {
        lowTempOutOfRangeStartedAt_ = 0;
        highTempOutOfRangeStartedAt_ = 0;
        setDiagnosticErrorState_(ErrorCode::TemperatureLowOutOfRangePersistent, false, now);
        setDiagnosticErrorState_(ErrorCode::TemperatureHighOutOfRangePersistent, false, now);
        return;
    }

    const float temperature = farm.plantClimate.temperature;
    const float minTarget = static_cast<float>(farm.climateTargets.temperatureMinC);
    const float maxTarget = static_cast<float>(farm.climateTargets.temperatureMaxC);

    if (temperature < minTarget) {
        if (lowTempOutOfRangeStartedAt_ == 0) {
            lowTempOutOfRangeStartedAt_ = now;
        }

        highTempOutOfRangeStartedAt_ = 0;
        setDiagnosticErrorState_(ErrorCode::TemperatureHighOutOfRangePersistent, false, now);
        setDiagnosticErrorState_(
            ErrorCode::TemperatureLowOutOfRangePersistent,
            now - lowTempOutOfRangeStartedAt_ >= temperatureOutOfRangeErrorDelayMs,
            now
        );
        return;
    }

    if (temperature > maxTarget) {
        if (highTempOutOfRangeStartedAt_ == 0) {
            highTempOutOfRangeStartedAt_ = now;
        }

        lowTempOutOfRangeStartedAt_ = 0;
        setDiagnosticErrorState_(ErrorCode::TemperatureLowOutOfRangePersistent, false, now);
        setDiagnosticErrorState_(
            ErrorCode::TemperatureHighOutOfRangePersistent,
            now - highTempOutOfRangeStartedAt_ >= temperatureOutOfRangeErrorDelayMs,
            now
        );
        return;
    }

    lowTempOutOfRangeStartedAt_ = 0;
    highTempOutOfRangeStartedAt_ = 0;
    setDiagnosticErrorState_(ErrorCode::TemperatureLowOutOfRangePersistent, false, now);
    setDiagnosticErrorState_(ErrorCode::TemperatureHighOutOfRangePersistent, false, now);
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
            now - intakeFanNoRpmStartedAt_ >= fanNoRpmErrorDelayMs,
            now
        );
    } else {
        intakeFanNoRpmStartedAt_ = 0;
        setDiagnosticErrorState_(ErrorCode::FanIntakeCannotStop, false, now);
    }

    if (farm.fanStatus.exhaustRpm == 0) {
        if (exhaustFanNoRpmStartedAt_ == 0) {
            exhaustFanNoRpmStartedAt_ = now;
        }
        setDiagnosticErrorState_(
            ErrorCode::FanExhaustCannotStop,
            now - exhaustFanNoRpmStartedAt_ >= fanNoRpmErrorDelayMs,
            now
        );
    } else {
        exhaustFanNoRpmStartedAt_ = 0;
        setDiagnosticErrorState_(ErrorCode::FanExhaustCannotStop, false, now);
    }
}

void FarmController::setDiagnosticErrorState_(const ErrorCode code, const bool isActive, const unsigned long now) {
    ErrorLogState::Entry* entry = getErrorByCode(farm.errorLog, code);
    if (isActive) {
        if (entry == nullptr) {
            addError(farm.errorLog, code, true, now);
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
    if (!climate.isValid) {
        return false;
    }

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
