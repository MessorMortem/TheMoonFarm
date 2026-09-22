#include "ui/screens/settings/SoilSetScreen.h"

namespace {
    // Matches FarmController::soilMoisturePercentFromRaw_'s ADC scale exactly, so a threshold set
    // here means the same thing as the live percent reading shown right above it.
    constexpr float soilSensorAdcMaxValue = 4095.0F;

    // Label in a left-aligned zone, value right-aligned in its own zone - the value's fixed width
    // (see the %3d/%3u formats below) keeps the trailing '%' pinned to the same column regardless of
    // the number's magnitude, same trick as ManualFanSetScreen/WateringSetScreen's duty/duration.
    constexpr uint8_t labelZoneWidth = 12;
    constexpr uint8_t valueZoneCol = labelZoneWidth;
    constexpr uint8_t valueZoneWidth = 16 - labelZoneWidth;
}

void SoilSetScreen::enter() {
    repeat_ = AdjustmentRepeat{};
    thresholdPercent_ = percentFromRaw_(farm.soilMoistureSettings.dryThresholdRaw);
}

void SoilSetScreen::render() {
    renderer.printAligned(0, 0, labelZoneWidth, ScreenRenderer::TextAlign::Left, "SOIL");
    if (farm.soilMoisture.isValid) {
        renderer.printAligned(
            valueZoneCol, 0, valueZoneWidth, ScreenRenderer::TextAlign::Right,
            "%3d%%", static_cast<int>(farm.soilMoisture.moisturePercent)
        );
    } else {
        renderer.printAligned(valueZoneCol, 0, valueZoneWidth, ScreenRenderer::TextAlign::Right, "---%%");
    }

    renderer.printAligned(0, 1, labelZoneWidth, ScreenRenderer::TextAlign::Left, "THRESHOLD");
    const ScreenRenderer::Blinking blinking = ScreenRenderer::createBlinking(0, 3);
    renderer.printAligned(
        valueZoneCol, 1, valueZoneWidth, ScreenRenderer::TextAlign::Right,
        blinking, "%3u%%", thresholdPercent_
    );
}

void SoilSetScreen::onConfirmLongPress() {
    save_();
    requestScreen(ScreenId::Settings);
}

void SoilSetScreen::onCancelClick() {
    requestScreen(ScreenId::Settings);
}

uint8_t SoilSetScreen::clampPercent_(const int16_t value) {
    if (value < 0) {
        return 0;
    }

    if (value > 100) {
        return 100;
    }

    return static_cast<uint8_t>(value);
}

uint8_t SoilSetScreen::percentFromRaw_(const uint16_t raw) {
    const float percent = 100.0F - (static_cast<float>(raw) / soilSensorAdcMaxValue) * 100.0F;
    return clampPercent_(static_cast<int16_t>(percent + 0.5F));
}

uint16_t SoilSetScreen::rawFromPercent_(const uint8_t percent) {
    const float raw = soilSensorAdcMaxValue * (100.0F - static_cast<float>(percent)) / 100.0F;
    return static_cast<uint16_t>(constrain(raw + 0.5F, 0.0F, soilSensorAdcMaxValue));
}

void SoilSetScreen::applyDelta_(const int8_t delta) {
    thresholdPercent_ = clampPercent_(static_cast<int16_t>(thresholdPercent_) + delta);
}

void SoilSetScreen::save_() const {
    farm.soilMoistureSettings.dryThresholdRaw = rawFromPercent_(thresholdPercent_);
}
