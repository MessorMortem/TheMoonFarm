#include <Arduino.h>
#include <Wire.h>
#include <LCD-I2C.h>
#include <TimeLib.h>
#include <esp_system.h>

#include "app/BoardConfig.h"
#include "core/Buttons.h"
#include "app/AppState.h"
#include "app/ClockModule.h"
#include "app/EepromStorage.h"
#include "app/HistoryRecorder.h"
#include "app/HistoryStore.h"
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
#include "ui/screens/settings/SoilSetScreen.h"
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
SoilSetScreen soilSetScreen(renderer, appState.farm, appState.ui);
WifiProvisioning wifiProvisioning;
HistoryStore historyStore;
HistoryRecorder historyRecorder(appState.farm, historyStore);
NetworkApiServer networkApiServer(appState.farm, historyStore);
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
    wifiSettingsScreen,
    soilSetScreen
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

void logResetReason() {
    const char* reasonText;
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: reasonText = "POWER-ON"; break;
        case ESP_RST_EXT: reasonText = "EXTERNAL PIN"; break;
        case ESP_RST_SW: reasonText = "SOFTWARE (esp_restart)"; break;
        case ESP_RST_PANIC: reasonText = "PANIC/EXCEPTION"; break;
        case ESP_RST_INT_WDT: reasonText = "INTERRUPT WATCHDOG"; break;
        case ESP_RST_TASK_WDT: reasonText = "TASK WATCHDOG"; break;
        case ESP_RST_WDT: reasonText = "OTHER WATCHDOG"; break;
        case ESP_RST_DEEPSLEEP: reasonText = "DEEP SLEEP WAKE"; break;
        case ESP_RST_BROWNOUT: reasonText = "BROWNOUT"; break;
        case ESP_RST_SDIO: reasonText = "SDIO"; break;
        default: reasonText = "UNKNOWN"; break;
    }
    Serial.print(F("RESET REASON: "));
    Serial.println(reasonText);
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

void serviceNetwork() {
    wifiProvisioning.process();

    static bool wasConnected = false;
    const bool isConnected = wifiProvisioning.isConnected();
    if (isConnected && !wasConnected) {
        networkApiServer.init(wifiProvisioning.deviceName());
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
    logResetReason();

    Wire.begin(BoardConfig::displaySdaPin, BoardConfig::displaySclPin, BoardConfig::i2cClockHz);
    runClockStartupProbe();

    eepromStorage.init();
    farmController.init();
    historyStore.init();
    historyRecorder.init(static_cast<uint8_t>(esp_reset_reason()));
    wifiProvisioning.init();

    setupButtons();
    ui.init();
}

namespace {
    // Debug-only health line: per-stage worst-case loop() time and heap state, printed every 60 s.
    constexpr uint8_t loopStageCount = 6;
    constexpr unsigned long healthLogIntervalMs = 60000UL;
    uint32_t stageMaxUs[loopStageCount] = {};
    uint32_t loopMaxUs = 0;
    unsigned long lastHealthLogAt = 0;

    void logHealth(const unsigned long nowMs) {
        Serial.printf(
            "HEALTH up=%lus heap=%u min=%u maxblk=%u stack=%u loopMax=%luus stages[btn,farm,hist,ui,eep,net]=%lu,%lu,%lu,%lu,%lu,%lu us\n",
            nowMs / 1000UL, ESP.getFreeHeap(), ESP.getMinFreeHeap(), ESP.getMaxAllocHeap(),
            uxTaskGetStackHighWaterMark(nullptr), static_cast<unsigned long>(loopMaxUs),
            static_cast<unsigned long>(stageMaxUs[0]), static_cast<unsigned long>(stageMaxUs[1]),
            static_cast<unsigned long>(stageMaxUs[2]), static_cast<unsigned long>(stageMaxUs[3]),
            static_cast<unsigned long>(stageMaxUs[4]), static_cast<unsigned long>(stageMaxUs[5])
        );
        loopMaxUs = 0;
        for (uint8_t i = 0; i < loopStageCount; i++) {
            stageMaxUs[i] = 0;
        }
    }

    void timeStage(const uint8_t stage, uint32_t& mark) {
        const uint32_t nowUs = micros();
        const uint32_t elapsed = nowUs - mark;
        if (elapsed > stageMaxUs[stage]) {
            stageMaxUs[stage] = elapsed;
        }
        mark = nowUs;
    }
}

void loop() {
    const uint32_t startUs = micros();
    uint32_t mark = startUs;
    btn.pullEvents();
    timeStage(0, mark);
    farmController.loop();
    timeStage(1, mark);
    historyRecorder.loop();
    timeStage(2, mark);
    ui.loop();
    timeStage(3, mark);
    eepromStorage.sync();
    timeStage(4, mark);
    serviceNetwork();
    timeStage(5, mark);

    if (mark - startUs > loopMaxUs) {
        loopMaxUs = mark - startUs;
    }
    const unsigned long nowMs = millis();
    if (nowMs - lastHealthLogAt >= healthLogIntervalMs) {
        lastHealthLogAt = nowMs;
        logHealth(nowMs);
    }
}
