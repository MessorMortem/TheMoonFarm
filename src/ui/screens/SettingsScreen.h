#ifndef THEMOONFARM_SETTINGSPAGE_H
#define THEMOONFARM_SETTINGSPAGE_H

#include "ui/Screen.h"
#include "ui/Icons.h"

class SettingsScreen : public Screen  {
public:
    explicit SettingsScreen(ScreenRenderer &screenRenderer, FarmState& farmState, UiState& uiState)
        : Screen(screenRenderer, farmState, uiState) {
    }

    void loadSymbols() override;

    void enter() override;

    void render() override;

    void onUpClick() override;

    void onConfirmClick() override;

    void onDownClick() override;

    void onCancelClick() override;
};


#endif //THEMOONFARM_SETTINGSPAGE_H
