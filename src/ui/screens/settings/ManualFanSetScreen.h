#ifndef THEMOONFARM_MANUALFANSETSCREEN_H
#define THEMOONFARM_MANUALFANSETSCREEN_H

#include "ui/RepeatAdjustableScreen.h"
#include "ui/Icons.h"

class ManualFanSetScreen : public RepeatAdjustableScreen {
public:
    explicit ManualFanSetScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
        : RepeatAdjustableScreen(screenRenderer, farmState, uiState) {
    }

    void loadSymbols() override;

    void enter() override;
    void render() override;

    void onConfirmClick() override;
    void onConfirmLongPress() override;
    void onCancelClick() override;

private:
    static uint8_t adjustDuty_(uint8_t duty, int8_t delta);

    void applyDelta_(int8_t delta) override;
    void save_() const;
    uint8_t& selectedDuty_();
    const char* selectedLabel_() const;
    ScreenRenderer::Blinking dutyBlink_() const;

    FanSelector selectedFan_ = FanSelector::Intake;
    uint8_t intakeDuty_ = 0;
    uint8_t exhaustDuty_ = 0;
};

#endif //THEMOONFARM_MANUALFANSETSCREEN_H
