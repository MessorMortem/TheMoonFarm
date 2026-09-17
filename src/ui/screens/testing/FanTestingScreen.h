#ifndef THEMOONFARM_FANTESTINGSCREEN_H
#define THEMOONFARM_FANTESTINGSCREEN_H

#include "ui/RepeatAdjustableScreen.h"
#include "ui/Icons.h"

class FanTestingScreen : public RepeatAdjustableScreen {
public:
    explicit FanTestingScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
        : RepeatAdjustableScreen(screenRenderer, farmState, uiState) {
    }

    void loadSymbols() override;

    void enter() override;
    void render() override;

    void onConfirmClick() override;
    void onCancelClick() override;

private:
    static uint8_t adjustDuty_(uint8_t duty, int8_t delta);
    uint8_t& selectedDuty_();
    uint8_t selectedDuty_() const;
    uint16_t selectedRpm_() const;
    const char* selectedLabel_() const;
    ScreenRenderer::Blinking dutyBlink_() const;
    void applyDelta_(int8_t delta) override;
};

#endif //THEMOONFARM_FANTESTINGSCREEN_H
