#ifndef THEMOONFARM_MANUALFANSETSCREEN_H
#define THEMOONFARM_MANUALFANSETSCREEN_H

#include "core/AdjustmentRepeat.h"
#include "ui/Screen.h"
#include "ui/Icons.h"

class ManualFanSetScreen : public Screen {
public:
    explicit ManualFanSetScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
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
    void onConfirmLongPress() override;
    void onCancelClick() override;

private:
    static uint8_t adjustDuty_(uint8_t duty, int8_t delta);

    void applyDutyDelta_(int8_t delta);
    void save_() const;
    uint8_t& selectedDuty_();
    const char* selectedLabel_() const;
    ScreenRenderer::Blinking dutyBlink_() const;

    AdjustmentRepeat repeat_;
    FanSelector selectedFan_ = FanSelector::Intake;
    uint8_t intakeDuty_ = 0;
    uint8_t exhaustDuty_ = 0;
};

#endif //THEMOONFARM_MANUALFANSETSCREEN_H
