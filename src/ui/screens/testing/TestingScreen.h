#ifndef THEMOONFARM_TESTINGSCREEN_H
#define THEMOONFARM_TESTINGSCREEN_H

#include "ui/Screen.h"
#include "ui/Icons.h"

class TestingScreen : public Screen {
public:
    explicit TestingScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
        : Screen(screenRenderer, farmState, uiState) {
    }

    void loadSymbols() override;

    void render() override;

    void onUpClick() override;
    void onDownClick() override;
    void onConfirmClick() override;
    void onCancelClick() override;

private:
    void advancePage_(int8_t delta);
    ScreenRenderer::Blinking valueBlink_() const;
};

#endif //THEMOONFARM_TESTINGSCREEN_H
