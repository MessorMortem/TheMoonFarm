#ifndef THEMOONFARM_TIMESETSCREEN_H
#define THEMOONFARM_TIMESETSCREEN_H

#include "core/AdjustmentRepeat.h"
#include "ui/Screen.h"
#include "ui/Icons.h"

class TimeSetScreen : public Screen {
public:
    explicit TimeSetScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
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
    enum class Field : uint8_t {
        Hour = 0,
        Minute = 1,
    };

    void applyDelta_(int8_t delta);
    void save_() const;

    AdjustmentRepeat repeat_;
    Field selectedField_ = Field::Hour;
    uint8_t hour_ = 0;
    uint8_t minute_ = 0;
    ScreenRenderer::Blinking hourBlink_{};
    ScreenRenderer::Blinking minuteBlink_{};
};

#endif //THEMOONFARM_TIMESETSCREEN_H
