#include <Arduino.h>
#include <Wire.h>
#include <LCD-I2C.h>
#include <TimeLib.h>

#include "app/BoardConfig.h"
#include "core/Buttons.h"
#include "app/AppState.h"
#include "app/ClockModule.h"
#include "app/EepromStorage.h"
#include "app/RuntimeSecrets.h"
#include "domain/FarmController.h"
#include "ui/screens/testing/FanTestingScreen.h"
#include "ui/screens/settings/HumiditySetScreen.h"
#include "ui/screens/settings/LightIntervalScreen.h"
#include "ui/screens/settings/ManualFanSetScreen.h"
#include "ui/screens/settings/ErrorLogScreen.h"
#include "ui/ScreenRenderer.h"
#include "ui/screens/testing/TestingScreen.h"
#include "ui/screens/settings/TimeSetScreen.h"
#include "ui/screens/settings/TemperatureSetScreen.h"
#include "ui/screens/settings/WateringSetScreen.h"
#include "ui/screens/settings/WifiSettingsScreen.h"
#include "ui/UI.h"
#include "net/WifiProvisioning.h"
#include "net/NetworkApiServer.h"
#include "net/NtpSync.h"


Buttons btn;
AppState appState;
EepromStorage eepromStorage(appState.farm);
FarmController farmController(appState.farm);
LCD_I2C lcd(BoardConfig::lcdAddress, BoardConfig::lcdCols, BoardConfig::lcdRows);
ScreenRenderer renderer(lcd, Wire, BoardConfig::lcdAddress);
MainScreen mainScreen(renderer, appState.farm, appState.ui);
SettingsScreen settingsScreen(renderer, appState.farm, appState.ui);
FanTestingScreen fanTestingScreen(renderer, appState.farm, appState.ui);
TestingScreen testingScreen(renderer, appState.farm, appState.ui);
TimeSetScreen timeSetScreen(renderer, appState.farm, appState.ui);
LightIntervalScreen lightIntervalScreen(renderer, appState.farm, appState.ui);
HumiditySetScreen humiditySetScreen(renderer, appState.farm, appState.ui);
TemperatureSetScreen temperatureSetScreen(renderer, appState.farm, appState.ui);
WateringSetScreen wateringSetScreen(renderer, appState.farm, appState.ui);
ManualFanSetScreen manualFanSetScreen(renderer, appState.farm, appState.ui);
ErrorLogScreen errorLogScreen(renderer, appState.farm, appState.ui);
WifiProvisioning wifiProvisioning;
NetworkApiServer networkApiServer(appState.farm);
NtpSync ntpSync(appState.farm);
WifiSettingsScreen wifiSettingsScreen(renderer, appState.farm, appState.ui, wifiProvisioning);
UI ui(
    renderer,
    appState.farm,
    appState.ui,
    mainScreen,
    settingsScreen,
    fanTestingScreen,
    testingScreen,
    timeSetScreen,
    lightIntervalScreen,
    humiditySetScreen,
    temperatureSetScreen,
    wateringSetScreen,
    manualFanSetScreen,
    errorLogScreen,
    wifiSettingsScreen
);

bool tryGetActionFromPin(uint8_t pin, UI::UiAction& action) {
    switch (pin) {
        case BoardConfig::btnUpPin:
            action = UI::UiAction::Up;
            return true;
        case BoardConfig::btnDownPin:
            action = UI::UiAction::Down;
            return true;
        case BoardConfig::btnConfirmPin:
            action = UI::UiAction::Confirm;
            return true;
        case BoardConfig::btnCancelPin:
            action = UI::UiAction::Cancel;
            return true;
        default:
            return false;
    }
}

void handleButtonEvent(void* context, uint8_t pin, Buttons::ButtonEventType event) {
    UI* uiContext = static_cast<UI*>(context);
    if (uiContext == nullptr) {
        return;
    }

    UI::UiAction action;
    if (tryGetActionFromPin(pin, action)) {
        uiContext->handleAction(action, event);
    }
}

void bindButtonHandlers(uint8_t pin, UI& uiContext) {
    btn.onPress(pin, &uiContext, handleButtonEvent);
    btn.onRelease(pin, &uiContext, handleButtonEvent);
    btn.onClick(pin, &uiContext, handleButtonEvent);
    btn.onLongPress(pin, &uiContext, handleButtonEvent);
}

void setupButtons() {
    btn.addButton(BoardConfig::btnUpPin);
    btn.addButton(BoardConfig::btnDownPin);
    btn.addButton(BoardConfig::btnConfirmPin);
    btn.addButton(BoardConfig::btnCancelPin);

    btn.init();

    bindButtonHandlers(BoardConfig::btnUpPin, ui);
    bindButtonHandlers(BoardConfig::btnDownPin, ui);
    bindButtonHandlers(BoardConfig::btnConfirmPin, ui);
    bindButtonHandlers(BoardConfig::btnCancelPin, ui);
}

void runClockStartupProbe() {
    const ClockProbeResult probeResult = ClockModule::probe();

    if (probeResult.timeValid) {
        setTime(
            probeResult.hour,
            probeResult.minute,
            probeResult.second,
            probeResult.day,
            probeResult.month,
            static_cast<int>(2000 + probeResult.year)
        );

        char timeBuffer[48];
        snprintf(
            timeBuffer,
            sizeof(timeBuffer),
            probeResult.initializedFromBuildTime
                ? "RTC INIT OK %02u:%02u:%02u %02u-%02u-%04u"
                : "RTC PROBE OK %02u:%02u:%02u %02u-%02u-%04u",
            probeResult.hour,
            probeResult.minute,
            probeResult.second,
            probeResult.day,
            probeResult.month,
            static_cast<unsigned int>(2000 + probeResult.year)
        );
        Serial.println(timeBuffer);
    } else if (probeResult.busResponsive) {
        if (probeResult.initializedFromBuildTime) {
            Serial.println(F("RTC INIT FAILED"));
        } else {
            Serial.println(F("RTC PROBE RESP ERR"));
        }
    } else {
        Serial.println(F("RTC PROBE NO RESPONSE"));
    }
}

void loadNetworkSecrets() {
    uint8_t psk[SecureChannel::keySize];
    if (RuntimeSecrets::loadNetworkApiPsk(psk) && SecureChannel::configurePresharedKey(psk, sizeof(psk))) {
        Serial.println(F("NETWORK API PSK LOADED"));
    } else {
        Serial.println(F("NETWORK API PSK NOT FOUND - SECURE CHANNEL DISABLED, NETWORK API UNUSABLE"));
    }
}

void serviceNetwork() {
    wifiProvisioning.process();

    static bool wasConnected = false;
    const bool isConnected = wifiProvisioning.isConnected();
    if (isConnected && !wasConnected) {
        networkApiServer.init();
        ntpSync.notifyConnected();
    }
    wasConnected = isConnected;

    if (isConnected) {
        networkApiServer.loop();
        ntpSync.loop();
    }
}

void setup() {
    Serial.begin(115200);
    Serial.setDebugOutput(false);

    Wire.begin(BoardConfig::displaySdaPin, BoardConfig::displaySclPin, BoardConfig::i2cClockHz);
    runClockStartupProbe();

    eepromStorage.init();
    farmController.init();
    loadNetworkSecrets();
    wifiProvisioning.init();

    setupButtons();
    ui.init();
}

void loop() {
    btn.pullEvents();
    farmController.loop();
    ui.loop();
    eepromStorage.sync();
    serviceNetwork();
}
