#ifndef THEMOONFARM_WIFISETTINGSSCREEN_H
#define THEMOONFARM_WIFISETTINGSSCREEN_H

#include "net/WifiProvisioning.h"
#include "ui/Screen.h"

class WifiSettingsScreen : public Screen {
public:
    explicit WifiSettingsScreen(
        ScreenRenderer& screenRenderer,
        FarmState& farmState,
        UiState& uiState,
        WifiProvisioning& wifi
    ) : Screen(screenRenderer, farmState, uiState), wifi_(wifi) {
    }

    void render() override;

    void onConfirmLongPress() override;
    void onCancelClick() override;

private:
    WifiProvisioning& wifi_;
};

#endif //THEMOONFARM_WIFISETTINGSSCREEN_H
