#include "ui/screens/testing/FanTestingScreen.h"

void FanTestingScreen::loadSymbols() {
    renderer.createProgmemChar(8, BLOWER);
    renderer.createProgmemChar(1, INTAKE);
    renderer.createProgmemChar(2, EXHAUST);
}

void FanTestingScreen::enter() {
    repeat_ = AdjustmentRepeat{};
}

void FanTestingScreen::render() {
    renderer.printCentered(0, 0, 16, dutyBlink_(), "%s %u%%", selectedLabel_(), selectedDuty_());
    renderer.printCentered(0, 1, 16, "\x08 RPM: %u", selectedRpm_());
}

void FanTestingScreen::onConfirmClick() {
    uiState.navigation.selectedFan = uiState.navigation.selectedFan == FanSelector::Intake
        ? FanSelector::Exhaust
        : FanSelector::Intake;
    renderer.clear();
}

void FanTestingScreen::onCancelClick() {
    requestScreen(ScreenId::Testing);
}

uint8_t FanTestingScreen::adjustDuty_(const uint8_t duty, const int8_t delta) {
    int16_t nextDuty = static_cast<int16_t>(duty) + delta;

    if (nextDuty < 0) {
        nextDuty = 0;
    }

    if (nextDuty > 100) {
        nextDuty = 100;
    }

    return static_cast<uint8_t>(nextDuty);
}

uint8_t& FanTestingScreen::selectedDuty_() {
    return uiState.navigation.selectedFan == FanSelector::Intake
        ? farm.testingControl.intakeDuty
        : farm.testingControl.exhaustDuty;
}

uint8_t FanTestingScreen::selectedDuty_() const {
    return uiState.navigation.selectedFan == FanSelector::Intake
        ? farm.testingControl.intakeDuty
        : farm.testingControl.exhaustDuty;
}

uint16_t FanTestingScreen::selectedRpm_() const {
    return uiState.navigation.selectedFan == FanSelector::Intake
        ? farm.fanStatus.intakeRpm
        : farm.fanStatus.exhaustRpm;
}

const char* FanTestingScreen::selectedLabel_() const {
    return uiState.navigation.selectedFan == FanSelector::Intake
        ? "\x01 IN FAN"
        : "\x02 OUT FAN";
}

ScreenRenderer::Blinking FanTestingScreen::dutyBlink_() const {
    const uint8_t dutyStart = static_cast<uint8_t>(strlen(selectedLabel_()) + 1U);
    const uint8_t duty = selectedDuty_();
    uint8_t dutyLen = 1;
    if (duty >= 100U) {
        dutyLen = 3;
    } else if (duty >= 10U) {
        dutyLen = 2;
    }
    return ScreenRenderer::createBlinking(dutyStart, dutyLen);
}

void FanTestingScreen::applyDelta_(const int8_t delta) {
    selectedDuty_() = adjustDuty_(selectedDuty_(), delta);
}
