#ifndef THEMOONFARM_TIMESETSCREEN_H
#define THEMOONFARM_TIMESETSCREEN_H

#include "ui/RepeatAdjustableScreen.h"
#include "ui/Icons.h"

class TimeSetScreen : public RepeatAdjustableScreen {
public:
    explicit TimeSetScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
        : RepeatAdjustableScreen(screenRenderer, farmState, uiState) {
    }

    void loadSymbols() override;

    void enter() override;
    void render() override;

    void onConfirmClick() override;
    void onConfirmLongPress() override;
    void onCancelClick() override;

private:
    enum class Field : uint8_t {
        Hour = 0,
        Minute = 1,
    };

    void applyDelta_(int8_t delta) override;
    void save_() const;

    Field selectedField_ = Field::Hour;
    uint8_t hour_ = 0;
    uint8_t minute_ = 0;
    ScreenRenderer::Blinking hourBlink_{};
    ScreenRenderer::Blinking minuteBlink_{};
};

#endif //THEMOONFARM_TIMESETSCREEN_H
