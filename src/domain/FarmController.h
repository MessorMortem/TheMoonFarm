#ifndef THEMOONFARM_FARMCONTROLLER_H
#define THEMOONFARM_FARMCONTROLLER_H

#include <Arduino.h>

#include "app/AppState.h"
#include "domain/Dht22.h"

class FarmController {
public:
    explicit FarmController(FarmState& farmState);

    void init();
    void loop();

    // Derives what's actually applied to hardware from targets: testing mode overrides relay/fan
    // targets with its own values, and the humidifier is safety-forced off outside testing mode when
    // humidity control is disabled or a blocking diagnostic error is present. Shared by the actuator
    // update, diagnostics, and the network API telemetry - kept in one place so they can't drift.
    static RelayState activeRelays(const FarmState& farm);
    static uint8_t activeIntakeDuty(const FarmState& farm);
    static uint8_t activeExhaustDuty(const FarmState& farm);

private:
    static constexpr unsigned long sensorReadIntervalMs = 2500UL;

    enum class SensorSlot : uint8_t {
        Intake = 0,
        Plant = 1,
    };

    enum class SoilReadPhase : uint8_t {
        Idle = 0,
        Powering = 1,
        Sampling = 2,
    };

    void initSensors_();
    void initActuators_();
    void initFans_();
    void updateSensors_(unsigned long now);
    void updateSoilSensor_(unsigned long now);
    void updateActuators_();
    void updateLampSchedule_();
    void updateClimateRange_(unsigned long now);
    void updateHumidityControl_(unsigned long now);
    void updateWateringControl_(unsigned long now);
    bool shouldStartSoilTriggeredWatering_(unsigned long now);
    void updateFanControlMode_(unsigned long now);
    static uint8_t computeTemperatureDrivenFanDuty_(float temperatureC, uint8_t minC, uint8_t maxC);
    void updateFans_(unsigned long now);
    void runDiagnostics_(unsigned long now);
    void updateSensorDiagnostics_(unsigned long now);
    void updateImplausibleSensorDiagnostics_(unsigned long now);
    void updateHumidifierDiagnostics_(unsigned long now, bool humidifierActive);
    void updateClimateRangeDiagnostics_(unsigned long now);
    void updateRangeDiagnostic_(
        unsigned long now,
        int8_t status,
        unsigned long& lowStartedAt,
        unsigned long& highStartedAt,
        ErrorCode lowCode,
        ErrorCode highCode);
    void updateFanDiagnostics_(unsigned long now, uint8_t intakeDuty, uint8_t exhaustDuty);
    void updateWateringOverrunDiagnostics_(unsigned long now, bool pumpCommandedOn);
    void setDiagnosticErrorState_(ErrorCode code, bool isActive);
    bool plantReadingUsable_(unsigned long now) const;
    static int8_t rangeStatus_(
        int8_t previous, float value, float low, float high, float enterMargin, float exitHysteresis);
    static bool isClimateImplausible_(const ClimateState& climate);
    static bool areClimateValuesImplausible_(const ClimateState& climate);
    static bool isHumidityRisingExpected_(float humidityPercent);
    static bool isMinuteOfDayInSchedule_(uint16_t nowMinuteOfDay, uint16_t startMinuteOfDay, uint16_t endMinuteOfDay);
    void readSensor_(SensorSlot sensorSlot, unsigned long now);
    void updateClimateState_(ClimateState& climate, float humidity, float temperature, unsigned long now) const;
    void startSoilSensorRead_();
    void recordSoilSensorSample_(unsigned long now);
    void completeSoilSensorRead_(unsigned long now);
    void cancelSoilSensorRead_();
    unsigned long soilSensorPollIntervalMs_() const;
    unsigned long soilSensorDryTriggerDelayMs_() const;
    static float soilMoisturePercentFromRaw_(uint16_t raw);
    static void IRAM_ATTR handleIntakeTachInterrupt_();
    static void IRAM_ATTR handleExhaustTachInterrupt_();
    static uint32_t pwmTicksFromDuty_(uint8_t dutyPercent);
    static void setIntakeFanDuty_(uint8_t dutyPercent);
    static void setExhaustFanDuty_(uint8_t dutyPercent);
    static uint8_t relayLevel_(bool isEnabled);

    FarmState& farm;

    Dht22 intakeDht_;
    Dht22 plantDht_;

    unsigned long lastSensorReadAt_ = 0;
    unsigned long lastFanSampleAt_ = 0;
    SensorSlot nextSensorToRead_ = SensorSlot::Intake;
    SoilReadPhase soilReadPhase_ = SoilReadPhase::Idle;
    unsigned long soilReadPhaseStartedAt_ = 0;
    unsigned long lastSoilSampleAt_ = 0;
    unsigned long lastSoilReadCompletedAt_ = 0;
    uint32_t soilSampleAccumulator_ = 0;
    uint8_t soilSamplesCollected_ = 0;

    bool humidifierMonitorActive_ = false;
    unsigned long humidifierMonitorStartedAt_ = 0;
    float humidifierBaselineHumidity_ = 0.0f;

    unsigned long lowTempOutOfRangeStartedAt_ = 0;
    unsigned long highTempOutOfRangeStartedAt_ = 0;
    unsigned long lowHumidityOutOfRangeStartedAt_ = 0;
    unsigned long highHumidityOutOfRangeStartedAt_ = 0;

    unsigned long intakeFanNoRpmStartedAt_ = 0;
    unsigned long exhaustFanNoRpmStartedAt_ = 0;

    unsigned long wateringPulseStartedAt_ = 0;
    unsigned long lastWateringCompletedAt_ = 0;
    unsigned long pumpContinuousOnStartedAt_ = 0;
    unsigned long soilDryStartedAt_ = 0;
};

#endif //THEMOONFARM_FARMCONTROLLER_H
