#include "ui/screens/settings/HumiditySetScreen.h"

namespace {
    uint8_t decimalLength(const uint8_t value) {
        if (value >= 100U) {
            return 3;
        }
        if (value >= 10U) {
            return 2;
        }
        return 1;
    }
}

void HumiditySetScreen::loadSymbols() {
    renderer.createProgmemChar(8, HUMIDITY);
}

void HumiditySetScreen::enter() {
    repeat_ = AdjustmentRepeat{};
    selectedField_ = Field::Enabled;
    enabled_ = farm.climateTargets.humidityControlEnabled;
    min_ = farm.climateTargets.humidityMinPercent;
    max_ = farm.climateTargets.humidityMaxPercent;
}

void HumiditySetScreen::tick() {
    const int8_t delta = repeat_.consume(millis());
    if (delta != 0) {
        applyDelta_(delta);
    }
}

void HumiditySetScreen::render() {
    renderer.printCentered(0, 0, 16, "\x08 HUMIDITY CTRL");

    const char* modeText = enabled_ ? " ON" : "OFF";
    const uint8_t modeLen = static_cast<uint8_t>(strlen(modeText));
    const uint8_t minLen = decimalLength(min_);
    const uint8_t maxLen = decimalLength(max_);
    const uint8_t minStart = static_cast<uint8_t>(modeLen + 1U);
    const uint8_t maxStart = static_cast<uint8_t>(minStart + minLen + 1U);

    uint8_t blinkStart = 0;
    uint8_t blinkLen = 0;
    switch (selectedField_) {
        case Field::Enabled:
            blinkStart = 0;
            blinkLen = modeLen;

            break;
        case Field::Min:
            blinkStart = minStart;
            blinkLen = minLen;

            break;
        case Field::Max:
            blinkStart = maxStart;
            blinkLen = maxLen;

            break;
    }

    const ScreenRenderer::Blinking blinking = ScreenRenderer::createBlinking(blinkStart, blinkLen);
    renderer.printCentered(0, 1, 16, blinking, "%s %u-%u%%", modeText, min_, max_);
}

void HumiditySetScreen::onUpPress() {
    if (selectedField_ == Field::Enabled) {
        return;
    }
    repeat_.start(-1);
}

void HumiditySetScreen::onDownPress() {
    if (selectedField_ == Field::Enabled) {
        return;
    }
    repeat_.start(1);
}

void HumiditySetScreen::onUpRelease() {
    repeat_.stop(-1);
}

void HumiditySetScreen::onDownRelease() {
    repeat_.stop(1);
}

void HumiditySetScreen::onUpClick() {
    applyDelta_(-1);
}

void HumiditySetScreen::onDownClick() {
    applyDelta_(1);
}

void HumiditySetScreen::onConfirmClick() {
    switch (selectedField_) {
        case Field::Enabled:
            selectedField_ = Field::Min;
            break;
        case Field::Min:
            selectedField_ = Field::Max;
            break;
        case Field::Max:
            selectedField_ = Field::Enabled;
            break;
    }
}

void HumiditySetScreen::onConfirmLongPress() {
    save_();
    requestScreen(ScreenId::Settings);
}

void HumiditySetScreen::onCancelClick() {
    requestScreen(ScreenId::Settings);
}

uint8_t HumiditySetScreen::clampValue_(const int16_t value) {
    if (value < 0) {
        return 0;
    }

    if (value > 100) {
        return 100;
    }

    return static_cast<uint8_t>(value);
}

void HumiditySetScreen::applyDelta_(const int8_t delta) {
    if (selectedField_ == Field::Enabled) {
        if (delta != 0) {
            enabled_ = !enabled_;
        }
        return;
    }

    if (selectedField_ == Field::Min) {
        min_ = clampValue_(static_cast<int16_t>(min_) + delta);
        if (min_ > max_) {
            max_ = min_;
        }
        return;
    }

    max_ = clampValue_(static_cast<int16_t>(max_) + delta);
    if (max_ < min_) {
        min_ = max_;
    }
}

void HumiditySetScreen::save_() const {
    farm.climateTargets.humidityControlEnabled = enabled_;
    farm.climateTargets.humidityMinPercent = min_;
    farm.climateTargets.humidityMaxPercent = max_;
}

const char* HumiditySetScreen::fieldLabel_() const {
    switch (selectedField_) {
        case Field::Enabled:
            return "HUM CTRL MODE   ";
        case Field::Min:
            return "HUM MIN         ";
        case Field::Max:
        default:
            return "HUM MAX         ";
    }
}
