#ifndef THEMOONFARM_APPSTATE_H
#define THEMOONFARM_APPSTATE_H

#include <Arduino.h>
#include "app/ErrorCodes.h"

enum class ScreenId : uint8_t {
    Main = 0,
    Settings = 1,
    Testing = 2,
    FanTesting = 3,
    TimeSet = 4,
    LightInterval = 5,
    HumiditySet = 6,
    TemperatureSet = 7,
    WateringSet = 8,
    ManualFanSet = 9,
    ErrorLog = 10,
    WifiSettings = 11,
    SoilSet = 12,
};

enum class MainScreenPage : uint8_t {
    Time = 0,
    Fan = 1,
    Dht = 2,
    Count,
};

enum class TestingScreenPage : uint8_t {
    Pump = 0,
    Humidifier = 1,
    Lamp = 2,
    Fans = 3,
    Count,
};

enum class FanSelector : uint8_t {
    Intake = 0,
    Exhaust = 1,
};

struct LightSchedule {
    uint16_t startMinuteOfDay = 0;
    uint16_t endMinuteOfDay = 0;
};

struct ClimateTargets {
    bool humidityControlEnabled = false;
    uint8_t humidityMinPercent = 55;
    uint8_t humidityMaxPercent = 65;

    bool temperatureControlEnabled = false;
    uint8_t temperatureMinC = 22;
    uint8_t temperatureMaxC = 26;
};

struct WateringSettings {
    bool enabled = false;
    uint16_t intervalMinutes = 150;
    uint16_t durationSeconds = 3;
};

struct SoilMoistureSettings {
    uint16_t pollIntervalSeconds = 30;
    uint16_t dryThresholdRaw = 3000;
    uint16_t dryTriggerDelaySeconds = 300;
};

struct ManualFanSettings {
    uint8_t intakeDuty = 30;
    uint8_t exhaustDuty = 30;
};

// Which fans the temperature-driven algorithm may command. The fan it does not own becomes a
// "circulation" fan (blows on the plant, not part of climate control) and always follows
// ManualFanSettings. Only matters while temperature control is enabled - otherwise both fans are manual.
enum class FanClimateLayout : uint8_t {
    Both = 0,
    IntakeOnly = 1,
    ExhaustOnly = 2,
};

struct FanControlSettings {
    FanClimateLayout climateFans = FanClimateLayout::Both;
};

struct FanStatus {
    uint16_t intakeRpm = 0;
    uint8_t intakeDuty = 0;
    uint16_t exhaustRpm = 0;
    uint8_t exhaustDuty = 0;
};

struct ClimateState {
    float temperature = 0.0f;
    float humidity = 0.0f;
    bool isValid = false;
    unsigned long lastReadAt = 0;
    unsigned long lastSuccessfulReadAt = 0;
};

struct SoilMoistureState {
    uint16_t raw = 0;
    float moisturePercent = 0.0f;
    bool isValid = false;
    unsigned long lastReadAt = 0;
    unsigned long lastSuccessfulReadAt = 0;
};

struct RelayState {
    bool pumpEnabled = false;
    bool humidifierEnabled = false;
    bool lampEnabled = false;
};

// Immediate (no persistence delay) plant-area position against the configured control bounds, with a
// small hysteresis so it doesn't flicker at the boundary: -1 below min, 0 in range / not evaluated,
// +1 above max. Distinct from the *Persistent errors, which only fire after the excursion has lasted a
// long time - this is what the history log and charts use to show every excursion.
struct ClimateRangeStatus {
    int8_t temperature = 0;
    int8_t humidity = 0;
};

// What started the current/last pump pulse (see FarmController::updateWateringControl_).
enum class WateringTrigger : uint8_t {
    None = 0,
    Schedule = 1,
    SoilDry = 2,
};

struct TestingControlState {
    bool modeEnabled = false;
    RelayState relays;
    uint8_t intakeDuty = 0;
    uint8_t exhaustDuty = 0;
};

struct ErrorLogState {
    static constexpr uint8_t capacity = 16;

    struct Entry {
        ErrorCode code = ErrorCode::None;
        bool present = false;
        uint32_t lastSeenAt = 0;
    };

    uint8_t count = 0;
    Entry entries[capacity]{};
};

struct NavigationState {
    ScreenId currentScreen = ScreenId::Main;
    MainScreenPage mainPage = MainScreenPage::Time;
    uint8_t settingsItemIndex = 0;
    TestingScreenPage testingPage = TestingScreenPage::Pump;
    FanSelector selectedFan = FanSelector::Intake;
};

struct FarmState {
    LightSchedule lightSchedule;
    ClimateTargets climateTargets;
    WateringSettings watering;
    SoilMoistureSettings soilMoistureSettings;
    ManualFanSettings manualFan;
    FanControlSettings fanControl;
    FanStatus fanStatus;
    ClimateState intakeClimate;
    ClimateState plantClimate;
    SoilMoistureState soilMoisture;
    RelayState relays;
    ClimateRangeStatus plantRange;
    WateringTrigger wateringTrigger = WateringTrigger::None;
    TestingControlState testingControl;
    ErrorLogState errorLog;
};

struct UiState {
    NavigationState navigation;
};

struct AppState {
    FarmState farm;
    UiState ui;
};

#endif //THEMOONFARM_APPSTATE_H
