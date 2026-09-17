#include "ui/screens/settings/WateringSetScreen.h"

namespace {
    constexpr int16_t maxDurationSeconds = 99;
    constexpr uint8_t maxIntervalDays = 9;
    constexpr uint16_t minutesPerHour = 60;
    constexpr uint16_t minutesPerDay = 24 * minutesPerHour;
}

void WateringSetScreen::loadSymbols() {
    renderer.createProgmemChar(8, WATERING);
}

void WateringSetScreen::enter() {
    repeat_ = AdjustmentRepeat{};
    selectedField_ = Field::Enabled;
    enabled_ = farm.watering.enabled;
    intervalDay_ = dayFromIntervalMinutes_(farm.watering.intervalMinutes);
    intervalHour_ = hourFromIntervalMinutes_(farm.watering.intervalMinutes);
    intervalMinute_ = minuteFromIntervalMinutes_(farm.watering.intervalMinutes);
    if (intervalDay_ > maxIntervalDays) {
        intervalDay_ = maxIntervalDays;
    }
    durationSeconds_ = clampDuration_(farm.watering.durationSeconds);

    intervalDayBlink_ = ScreenRenderer::createBlinking(0, 1);
    intervalHourBlink_ = ScreenRenderer::createBlinking(3, 2);
    intervalMinuteBlink_ = ScreenRenderer::createBlinking(6, 2);
    durationBlink_ = ScreenRenderer::createBlinking(9, 2);
    activeValueBlink_ = nullptr;
}

void WateringSetScreen::tick() {
    const int8_t delta = repeat_.consume(millis());
    if (delta != 0) {
        applyDelta_(delta);
    }
}

void WateringSetScreen::render() {
    const char* modeText = enabled_ ? "ON " : "OFF";
    const ScreenRenderer::Blinking headerBlink = headerBlink_();
    renderer.printCentered(0, 0, 16, headerBlink, "\x08 WATERING %-3s", modeText);

    if (activeValueBlink_ != nullptr) {
        renderer.printCentered(0, 1, 16, *activeValueBlink_, "%01uD %02u:%02u %2us", intervalDay_, intervalHour_, intervalMinute_, durationSeconds_);
    } else {
        renderer.printCentered(0, 1, 16, "%01uD %02u:%02u %2us", intervalDay_, intervalHour_, intervalMinute_, durationSeconds_);
    }
}

void WateringSetScreen::onUpPress() {
    if (selectedField_ == Field::Enabled) {
        return;
    }
    repeat_.start(-1);
}

void WateringSetScreen::onDownPress() {
    if (selectedField_ == Field::Enabled) {
        return;
    }
    repeat_.start(1);
}

void WateringSetScreen::onUpRelease() {
    repeat_.stop(-1);
}

void WateringSetScreen::onDownRelease() {
    repeat_.stop(1);
}

void WateringSetScreen::onUpClick() {
    applyDelta_(-1);
}

void WateringSetScreen::onDownClick() {
    applyDelta_(1);
}

void WateringSetScreen::onConfirmClick() {
    switch (selectedField_) {
        case Field::Enabled:
            selectedField_ = Field::IntervalDay;
            activeValueBlink_ = &intervalDayBlink_;
            break;
        case Field::IntervalDay:
            selectedField_ = Field::IntervalHour;
            activeValueBlink_ = &intervalHourBlink_;
            break;
        case Field::IntervalHour:
            selectedField_ = Field::IntervalMinute;
            activeValueBlink_ = &intervalMinuteBlink_;
            break;
        case Field::IntervalMinute:
            selectedField_ = Field::DurationSeconds;
            activeValueBlink_ = &durationBlink_;
            break;
        case Field::DurationSeconds:
            selectedField_ = Field::Enabled;
            activeValueBlink_ = nullptr;
            break;
    }
}

void WateringSetScreen::onConfirmLongPress() {
    save_();
    requestScreen(ScreenId::Settings);
}

void WateringSetScreen::onCancelClick() {
    requestScreen(ScreenId::Settings);
}

uint8_t WateringSetScreen::wrapValue_(const uint8_t value, const int8_t delta, const uint8_t maxExclusive) {
    int16_t next = static_cast<int16_t>(value) + delta;

    while (next < 0) {
        next += maxExclusive;
    }

    while (next >= maxExclusive) {
        next -= maxExclusive;
    }

    return static_cast<uint8_t>(next);
}

uint16_t WateringSetScreen::clampDuration_(const int16_t value) {
    if (value < 0) {
        return 0;
    }

    if (value > maxDurationSeconds) {
        return maxDurationSeconds;
    }

    return static_cast<uint16_t>(value);
}

uint8_t WateringSetScreen::dayFromIntervalMinutes_(const uint16_t intervalMinutes) {
    return static_cast<uint8_t>(intervalMinutes / minutesPerDay);
}

uint8_t WateringSetScreen::hourFromIntervalMinutes_(const uint16_t intervalMinutes) {
    return static_cast<uint8_t>((intervalMinutes % minutesPerDay) / minutesPerHour);
}

uint8_t WateringSetScreen::minuteFromIntervalMinutes_(const uint16_t intervalMinutes) {
    return static_cast<uint8_t>(intervalMinutes % minutesPerHour);
}

void WateringSetScreen::applyDelta_(const int8_t delta) {
    switch (selectedField_) {
        case Field::Enabled:
            if (delta != 0) {
                enabled_ = !enabled_;
            }
            break;
        case Field::IntervalDay:
            intervalDay_ = wrapValue_(intervalDay_, delta, maxIntervalDays + 1);
            break;
        case Field::IntervalHour:
            intervalHour_ = wrapValue_(intervalHour_, delta, 24);
            break;
        case Field::IntervalMinute:
            intervalMinute_ = wrapValue_(intervalMinute_, delta, 60);
            break;
        case Field::DurationSeconds:
            durationSeconds_ = clampDuration_(static_cast<int16_t>(durationSeconds_) + delta);
            break;
    }
}

void WateringSetScreen::save_() const {
    farm.watering.enabled = enabled_;
    farm.watering.intervalMinutes = static_cast<uint16_t>(
        static_cast<uint32_t>(intervalDay_) * minutesPerDay +
        static_cast<uint32_t>(intervalHour_) * minutesPerHour +
        intervalMinute_
    );
    farm.watering.durationSeconds = durationSeconds_;
}

ScreenRenderer::Blinking WateringSetScreen::headerBlink_() const {
    if (selectedField_ != Field::Enabled) {
        return ScreenRenderer::Blinking{};
    }

    return ScreenRenderer::createBlinking(11, 3);
}
