#ifndef THEMOONFARM_ERRORLOGSCREEN_H
#define THEMOONFARM_ERRORLOGSCREEN_H

#include "ui/Screen.h"

class ErrorLogScreen : public Screen {
public:
    explicit ErrorLogScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
        : Screen(screenRenderer, farmState, uiState) {
    }

    void enter() override;
    void tick() override;
    void render() override;

    void onUpClick() override;
    void onDownClick() override;
    void onConfirmLongPress() override;
    void onCancelClick() override;

private:
    static uint8_t nthNewestIndex_(const ErrorLogState& log, uint8_t offset);
    void clear_();
    void resetScroll_();

    uint8_t viewOffset_ = 0;
    ScreenRenderer::Marquee marquee_{};
};

#endif //THEMOONFARM_ERRORLOGSCREEN_H
