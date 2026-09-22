#ifndef THEMOONFARM_UI_H
#define THEMOONFARM_UI_H

#include <Arduino.h>
#include "core/Buttons.h"
#include "ui/Screen.h"
#include "ui/ScreenRenderer.h"

#include "ui/screens/MainScreen.h"
#include "ui/screens/settings/ManualFanSetScreen.h"
#include "ui/screens/SettingsScreen.h"
#include "ui/screens/testing/FanTestingScreen.h"
#include "ui/screens/settings/HumiditySetScreen.h"
#include "ui/screens/settings/LightIntervalScreen.h"
#include "ui/screens/settings/ErrorLogScreen.h"
#include "ui/screens/testing/TestingScreen.h"
#include "ui/screens/settings/TimeSetScreen.h"
#include "ui/screens/settings/TemperatureSetScreen.h"
#include "ui/screens/settings/WateringSetScreen.h"
#include "ui/screens/settings/WifiSettingsScreen.h"
#include "ui/screens/settings/SoilSetScreen.h"


#ifndef RENDER_DELAY_MS
#define RENDER_DELAY_MS 100UL
#endif

#if RENDER_DELAY_MS <= 0
#error "RENDER_DELAY_MS must be greater than 0"
#endif

class UI {
public:
    enum class UiAction : uint8_t {
        Up = 0,
        Down = 1,
        Confirm = 2,
        Cancel = 3,
    };

    explicit UI(
        ScreenRenderer& screenRenderer,
        FarmState& farmState,
        UiState& uiState,
        MainScreen& mainScreen,
        SettingsScreen& settingsScreen,
        FanTestingScreen& fanTestingScreen,
        TestingScreen& testingScreen,
        TimeSetScreen& timeSetScreen,
        LightIntervalScreen& lightIntervalScreen,
        HumiditySetScreen& humiditySetScreen,
        TemperatureSetScreen& temperatureSetScreen,
        WateringSetScreen& wateringSetScreen,
        ManualFanSetScreen& manualFanSetScreen,
        ErrorLogScreen& errorLogScreen,
        WifiSettingsScreen& wifiSettingsScreen,
        SoilSetScreen& soilSetScreen
    ): renderer(screenRenderer), farm(farmState), uiState(uiState), mainScreen(mainScreen), settingsScreen(settingsScreen), fanTestingScreen(fanTestingScreen), testingScreen(testingScreen), timeSetScreen(timeSetScreen), lightIntervalScreen(lightIntervalScreen), humiditySetScreen(humiditySetScreen), temperatureSetScreen(temperatureSetScreen), wateringSetScreen(wateringSetScreen), manualFanSetScreen(manualFanSetScreen), errorLogScreen(errorLogScreen), wifiSettingsScreen(wifiSettingsScreen), soilSetScreen(soilSetScreen) {}

    void init();

    void loop();

    void showScreen(ScreenId screenId);

    void handleAction(UiAction action, Buttons::ButtonEventType event);
private:
    void (Screen::*resolveHandler(UiAction action, Buttons::ButtonEventType event))();

    void applyPendingScreenRequest();

    Screen* getScreenById(ScreenId screenId);

    void dispatchToCurrentScreen(void (Screen::*handler)());
    static bool isTestingScreen_(ScreenId screenId);
    void beginTestingMode_();
    void endTestingMode_();

    unsigned long lastRendered = 0;

    ScreenRenderer &renderer;
    FarmState& farm;
    UiState& uiState;

    MainScreen& mainScreen;
    SettingsScreen& settingsScreen;
    FanTestingScreen& fanTestingScreen;
    TestingScreen& testingScreen;
    TimeSetScreen& timeSetScreen;
    LightIntervalScreen& lightIntervalScreen;
    HumiditySetScreen& humiditySetScreen;
    TemperatureSetScreen& temperatureSetScreen;
    WateringSetScreen& wateringSetScreen;
    ManualFanSetScreen& manualFanSetScreen;
    ErrorLogScreen& errorLogScreen;
    WifiSettingsScreen& wifiSettingsScreen;
    SoilSetScreen& soilSetScreen;

    Screen* currentScreen = nullptr;
};


#endif //THEMOONFARM_UI_H
