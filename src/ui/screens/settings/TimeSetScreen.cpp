#include "ui/screens/settings/TimeSetScreen.h"

#include <TimeLib.h>

namespace {
    uint8_t wrapValue(const uint8_t value, const int8_t delta, const uint8_t maxExclusive) {
        int16_t next = static_cast<int16_t>(value) + delta;

        while (next < 0) {
            next += maxExclusive;
        }

        while (next >= maxExclusive) {
            next -= maxExclusive;
        }

        return static_cast<uint8_t>(next);
    }
}

void TimeSetScreen::loadSymbols() {
    renderer.createProgmemChar(8, CLOCK);
}

void TimeSetScreen::enter() {
    repeat_ = AdjustmentRepeat{};
    selectedField_ = Field::Hour;

    hour_ = hour();
    minute_ = minute();

    hourBlink_ = ScreenRenderer::createBlinking(0, 2);
    minuteBlink_ = ScreenRenderer::createBlinking(3, 2);
}

void TimeSetScreen::tick() {
    const int8_t delta = repeat_.consume(millis());
    if (delta != 0) {
        applyDelta_(delta);
    }
}

void TimeSetScreen::render() {
    renderer.printCentered(0, 0, 16, "\x08 CURRENT TIME");

    const ScreenRenderer::Blinking& activeBlink = selectedField_ == Field::Hour ? hourBlink_ : minuteBlink_;
    renderer.printCentered(0, 1, 16, activeBlink, "%02u:%02u", hour_, minute_);
}

void TimeSetScreen::onUpPress() {
    repeat_.start(-1);
}

void TimeSetScreen::onDownPress() {
    repeat_.start(1);
}

void TimeSetScreen::onUpRelease() {
    repeat_.stop(-1);
}

void TimeSetScreen::onDownRelease() {
    repeat_.stop(1);
}

void TimeSetScreen::onUpClick() {
    applyDelta_(-1);
}

void TimeSetScreen::onDownClick() {
    applyDelta_(1);
}

void TimeSetScreen::onConfirmClick() {
    selectedField_ = selectedField_ == Field::Hour ? Field::Minute : Field::Hour;
}

void TimeSetScreen::onConfirmLongPress() {
    save_();
    requestScreen(ScreenId::Settings);
}

void TimeSetScreen::onCancelClick() {
    requestScreen(ScreenId::Settings);
}

void TimeSetScreen::applyDelta_(const int8_t delta) {
    if (selectedField_ == Field::Hour) {
        hour_ = wrapValue(hour_, delta, 24);
        return;
    }

    minute_ = wrapValue(minute_, delta, 60);
}

void TimeSetScreen::save_() const {
    setTime(hour_, minute_, 0, day(), month(), year());
}
