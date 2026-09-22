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

struct TestingControlState {
    bool modeEnabled = false;
    RelayState relays;
    uint8_t intakeDuty = 0;
    uint8_t exhaustDuty = 0;
};

struct ErrorLogState {
    static constexpr uint8_t capacity = 12;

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
    FanStatus fanStatus;
    ClimateState intakeClimate;
    ClimateState plantClimate;
    SoilMoistureState soilMoisture;
    RelayState relays;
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
