#include "ui/screens/settings/ManualFanSetScreen.h"

void ManualFanSetScreen::loadSymbols() {
    renderer.createProgmemChar(8, BLOWER);
    renderer.createProgmemChar(1, INTAKE);
    renderer.createProgmemChar(2, EXHAUST);
}

void ManualFanSetScreen::enter() {
    repeat_ = AdjustmentRepeat{};
    selectedFan_ = FanSelector::Intake;
    intakeDuty_ = farm.manualFan.intakeDuty;
    exhaustDuty_ = farm.manualFan.exhaustDuty;
}

void ManualFanSetScreen::render() {
    renderer.printCentered(0, 0, 16, "\x08 MANUAL FAN");
    renderer.printCentered(0, 1, 16, dutyBlink_(), "%s %3u%%", selectedLabel_(), selectedDuty_());
}

void ManualFanSetScreen::onConfirmClick() {
    selectedFan_ = selectedFan_ == FanSelector::Intake
        ? FanSelector::Exhaust
        : FanSelector::Intake;
}

void ManualFanSetScreen::onConfirmLongPress() {
    save_();
    requestScreen(ScreenId::Settings);
}

void ManualFanSetScreen::onCancelClick() {
    requestScreen(ScreenId::Settings);
}

uint8_t ManualFanSetScreen::adjustDuty_(const uint8_t duty, const int8_t delta) {
    int16_t nextDuty = static_cast<int16_t>(duty) + delta;

    if (nextDuty < 0) {
        nextDuty = 0;
    }

    if (nextDuty > 100) {
        nextDuty = 100;
    }

    return static_cast<uint8_t>(nextDuty);
}

void ManualFanSetScreen::applyDelta_(const int8_t delta) {
    selectedDuty_() = adjustDuty_(selectedDuty_(), delta);
}

void ManualFanSetScreen::save_() const {
    farm.manualFan.intakeDuty = intakeDuty_;
    farm.manualFan.exhaustDuty = exhaustDuty_;
}

uint8_t& ManualFanSetScreen::selectedDuty_() {
    return selectedFan_ == FanSelector::Intake ? intakeDuty_ : exhaustDuty_;
}

const char* ManualFanSetScreen::selectedLabel_() const {
    return selectedFan_ == FanSelector::Intake ? "\x01 INTAKE" : "\x02 EXHAUST";
}

ScreenRenderer::Blinking ManualFanSetScreen::dutyBlink_() const {
    const uint8_t dutyStart = static_cast<uint8_t>(strlen(selectedLabel_()) + 1U);
    return ScreenRenderer::createBlinking(dutyStart, 3);
}
