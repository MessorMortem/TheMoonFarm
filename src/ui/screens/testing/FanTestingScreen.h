#ifndef THEMOONFARM_FANTESTINGSCREEN_H
#define THEMOONFARM_FANTESTINGSCREEN_H

#include "core/AdjustmentRepeat.h"
#include "ui/Screen.h"
#include "ui/Icons.h"

class FanTestingScreen : public Screen {
public:
    explicit FanTestingScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
        : Screen(screenRenderer, farmState, uiState) {
    }

    void loadSymbols() override;

    void enter() override;
    void tick() override;
    void render() override;

    void onUpPress() override;
    void onDownPress() override;
    void onUpRelease() override;
    void onDownRelease() override;
    void onUpClick() override;
    void onDownClick() override;
    void onConfirmClick() override;
    void onCancelClick() override;

private:
    static uint8_t adjustDuty_(uint8_t duty, int8_t delta);
    uint8_t& selectedDuty_();
    uint8_t selectedDuty_() const;
    uint16_t selectedRpm_() const;
    const char* selectedLabel_() const;
    ScreenRenderer::Blinking dutyBlink_() const;
    void applyDutyDelta_(int8_t delta);

    AdjustmentRepeat repeat_;
};

#endif //THEMOONFARM_FANTESTINGSCREEN_H
