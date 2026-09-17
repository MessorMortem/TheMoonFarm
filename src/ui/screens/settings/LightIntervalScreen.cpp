#include "ui/screens/settings/LightIntervalScreen.h"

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

void LightIntervalScreen::loadSymbols() {
    renderer.createProgmemChar(8, LAMP);
}

void LightIntervalScreen::enter() {
    repeat_ = AdjustmentRepeat{};
    selectedField_ = Field::StartHour;
    startHour_ = hourFromMinuteOfDay_(farm.lightSchedule.startMinuteOfDay);
    startMinute_ = minuteFromMinuteOfDay_(farm.lightSchedule.startMinuteOfDay);
    endHour_ = hourFromMinuteOfDay_(farm.lightSchedule.endMinuteOfDay);
    endMinute_ = minuteFromMinuteOfDay_(farm.lightSchedule.endMinuteOfDay);

    startHourBlink_ = ScreenRenderer::createBlinking(0, 2);
    startMinuteBlink_ = ScreenRenderer::createBlinking(3, 2);
    endHourBlink_ = ScreenRenderer::createBlinking(6, 2);
    endMinuteBlink_ = ScreenRenderer::createBlinking(9, 2);
    activeBlink_ = &startHourBlink_;
}

void LightIntervalScreen::tick() {
    const int8_t delta = repeat_.consume(millis());
    if (delta != 0) {
        applyDelta_(delta);
    }
}

void LightIntervalScreen::render() {
    renderer.printCentered(0, 0, 16, "\x08 LIGHT INTERVAL");

    if (activeBlink_ != nullptr) {
        renderer.printCentered(0, 1, 16, *activeBlink_, "%02u:%02u-%02u:%02u", startHour_, startMinute_, endHour_, endMinute_);
    } else {
        renderer.printCentered(0, 1, 16, "%02u:%02u-%02u:%02u", startHour_, startMinute_, endHour_, endMinute_);
    }
}

void LightIntervalScreen::onUpPress() {
    repeat_.start(-1);
}

void LightIntervalScreen::onDownPress() {
    repeat_.start(1);
}

void LightIntervalScreen::onUpRelease() {
    repeat_.stop(-1);
}

void LightIntervalScreen::onDownRelease() {
    repeat_.stop(1);
}

void LightIntervalScreen::onUpClick() {
    applyDelta_(-1);
}

void LightIntervalScreen::onDownClick() {
    applyDelta_(1);
}

void LightIntervalScreen::onConfirmClick() {
    switch (selectedField_) {
        case Field::StartHour:
            selectedField_ = Field::StartMinute;
            activeBlink_ = &startMinuteBlink_;
            break;
        case Field::StartMinute:
            selectedField_ = Field::EndHour;
            activeBlink_ = &endHourBlink_;
            break;
        case Field::EndHour:
            selectedField_ = Field::EndMinute;
            activeBlink_ = &endMinuteBlink_;
            break;
        case Field::EndMinute:
            selectedField_ = Field::StartHour;
            activeBlink_ = &startHourBlink_;
            break;
    }
}

void LightIntervalScreen::onConfirmLongPress() {
    save_();
    requestScreen(ScreenId::Settings);
}

void LightIntervalScreen::onCancelClick() {
    requestScreen(ScreenId::Settings);
}

uint8_t LightIntervalScreen::hourFromMinuteOfDay_(const uint16_t minuteOfDay) {
    return static_cast<uint8_t>((minuteOfDay / 60U) % 24U);
}

uint8_t LightIntervalScreen::minuteFromMinuteOfDay_(const uint16_t minuteOfDay) {
    return static_cast<uint8_t>(minuteOfDay % 60U);
}

uint16_t LightIntervalScreen::minuteOfDayFromParts_(const uint8_t hour, const uint8_t minute) {
    return static_cast<uint16_t>(hour * 60U + minute);
}

void LightIntervalScreen::applyDelta_(const int8_t delta) {
    switch (selectedField_) {
        case Field::StartHour:
            startHour_ = wrapValue(startHour_, delta, 24);
            break;
        case Field::StartMinute:
            startMinute_ = wrapValue(startMinute_, delta, 60);
            break;
        case Field::EndHour:
            endHour_ = wrapValue(endHour_, delta, 24);
            break;
        case Field::EndMinute:
            endMinute_ = wrapValue(endMinute_, delta, 60);
            break;
    }
}

void LightIntervalScreen::save_() const {
    farm.lightSchedule.startMinuteOfDay = minuteOfDayFromParts_(startHour_, startMinute_);
    farm.lightSchedule.endMinuteOfDay = minuteOfDayFromParts_(endHour_, endMinute_);
}
