#ifndef THEMOONFARM_SOILSETSCREEN_H
#define THEMOONFARM_SOILSETSCREEN_H

#include "ui/RepeatAdjustableScreen.h"

class SoilSetScreen : public RepeatAdjustableScreen {
public:
    explicit SoilSetScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
        : RepeatAdjustableScreen(screenRenderer, farmState, uiState) {
    }

    void enter() override;
    void render() override;

    void onConfirmLongPress() override;
    void onCancelClick() override;

private:
    static uint8_t clampPercent_(int16_t value);
    static uint8_t percentFromRaw_(uint16_t raw);
    static uint16_t rawFromPercent_(uint8_t percent);
    void applyDelta_(int8_t delta) override;
    void save_() const;

    // Threshold is edited here in moisture percent (matches what's shown as the live reading, and
    // how a human thinks about "water when it drops below X%") - converted to/from the raw ADC value
    // the domain logic and network API actually store/compare against (see FarmController's identical
    // raw<->percent formula).
    uint8_t thresholdPercent_ = 0;
};

#endif //THEMOONFARM_SOILSETSCREEN_H
