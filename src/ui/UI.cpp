#include "ui/UI.h"

void UI::init() {
    renderer.init();

    mainScreen.init();
    settingsScreen.init();
    fanTestingScreen.init();
    testingScreen.init();
    timeSetScreen.init();
    lightIntervalScreen.init();
    humiditySetScreen.init();
    temperatureSetScreen.init();
    wateringSetScreen.init();
    manualFanSetScreen.init();
    errorLogScreen.init();
    wifiSettingsScreen.init();
    soilSetScreen.init();

    showScreen(uiState.navigation.currentScreen);
}

void UI::loop() {
    const unsigned long now = millis();

    if (currentScreen == nullptr) {
        return;
    }

    if (renderer.pollDisplayHealth(now)) {
        currentScreen->loadSymbols();
        currentScreen->render();
        renderer.update(true);
        lastRendered = now;
    }

    currentScreen->tick();
    applyPendingScreenRequest();

    if (now - lastRendered < RENDER_DELAY_MS) {
        return;
    }

    currentScreen->render();

    renderer.update();
    lastRendered = now;
}

void UI::showScreen(const ScreenId screenId) {
    Screen* screen = getScreenById(screenId);
    if (screen == nullptr || currentScreen == screen) {
        return;
    }

    const ScreenId currentScreenId = uiState.navigation.currentScreen;
    const bool isLeavingTesting = isTestingScreen_(currentScreenId) && !isTestingScreen_(screenId);
    const bool isEnteringTesting = !isTestingScreen_(currentScreenId) && isTestingScreen_(screenId);

    if (currentScreen != nullptr) {
        currentScreen->leave();
    }

    if (isLeavingTesting) {
        endTestingMode_();
    }

    if (isEnteringTesting) {
        beginTestingMode_();
    }

    uiState.navigation.currentScreen = screenId;
    currentScreen = screen;
    renderer.clear();
    currentScreen->loadSymbols();
    currentScreen->enter();
    currentScreen->render();
    renderer.update(true);
    lastRendered = millis();
}

void UI::applyPendingScreenRequest() {
    if (currentScreen == nullptr) {
        return;
    }

    ScreenId requestedScreenId;
    if (currentScreen->takeRequestedScreen(requestedScreenId)) {
        showScreen(requestedScreenId);
    }
}

Screen* UI::getScreenById(const ScreenId screenId) {
    switch (screenId) {
        case ScreenId::Main:
            return &mainScreen;
        case ScreenId::Settings:
            return &settingsScreen;
        case ScreenId::FanTesting:
            return &fanTestingScreen;
        case ScreenId::Testing:
            return &testingScreen;
        case ScreenId::TimeSet:
            return &timeSetScreen;
        case ScreenId::LightInterval:
            return &lightIntervalScreen;
        case ScreenId::HumiditySet:
            return &humiditySetScreen;
        case ScreenId::TemperatureSet:
            return &temperatureSetScreen;
        case ScreenId::WateringSet:
            return &wateringSetScreen;
        case ScreenId::ManualFanSet:
            return &manualFanSetScreen;
        case ScreenId::ErrorLog:
            return &errorLogScreen;
        case ScreenId::WifiSettings:
            return &wifiSettingsScreen;
        case ScreenId::SoilSet:
            return &soilSetScreen;
        default:
            return nullptr;
    }
}

void UI::dispatchToCurrentScreen(void (Screen::*handler)()) {
    if (currentScreen != nullptr) {
        (currentScreen->*handler)();
    }
}

bool UI::isTestingScreen_(const ScreenId screenId) {
    return screenId == ScreenId::Testing || screenId == ScreenId::FanTesting;
}

void UI::beginTestingMode_() {
    farm.testingControl.modeEnabled = true;
    farm.testingControl.relays = farm.relays;
    farm.testingControl.intakeDuty = farm.fanStatus.intakeDuty;
    farm.testingControl.exhaustDuty = farm.fanStatus.exhaustDuty;
}

void UI::endTestingMode_() {
    farm.testingControl.modeEnabled = false;
}

void (Screen::*UI::resolveHandler(const UiAction action, const Buttons::ButtonEventType event))() {
    switch (event) {
        case Buttons::PRESS:
            switch (action) {
                case UiAction::Up: return &Screen::onUpPress;
                case UiAction::Down: return &Screen::onDownPress;
                case UiAction::Confirm: return &Screen::onConfirmPress;
                case UiAction::Cancel: return &Screen::onCancelPress;
            }
            break;
        case Buttons::RELEASE:
            switch (action) {
                case UiAction::Up: return &Screen::onUpRelease;
                case UiAction::Down: return &Screen::onDownRelease;
                case UiAction::Confirm: return &Screen::onConfirmRelease;
                case UiAction::Cancel: return &Screen::onCancelRelease;
            }
            break;
        case Buttons::CLICK:
            switch (action) {
                case UiAction::Up: return &Screen::onUpClick;
                case UiAction::Down: return &Screen::onDownClick;
                case UiAction::Confirm: return &Screen::onConfirmClick;
                case UiAction::Cancel: return &Screen::onCancelClick;
            }
            break;
        case Buttons::LONG_PRESS:
            switch (action) {
                case UiAction::Up: return &Screen::onUpLongPress;
                case UiAction::Down: return &Screen::onDownLongPress;
                case UiAction::Confirm: return &Screen::onConfirmLongPress;
                case UiAction::Cancel: return &Screen::onCancelLongPress;
            }
            break;
    }

    return nullptr;
}

void UI::handleAction(const UiAction action, const Buttons::ButtonEventType event) {
    void (Screen::*handler)() = resolveHandler(action, event);
    if (handler != nullptr) {
        dispatchToCurrentScreen(handler);
        applyPendingScreenRequest();
    }
}
