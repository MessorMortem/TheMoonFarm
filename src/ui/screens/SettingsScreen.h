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

private:
    void drawItemIcon_(uint8_t itemIndex, uint8_t row);

    // Slots 3/4 are reprogrammed on the fly (see SETTINGS_ITEM_ICONS in the .cpp) - at most 2 item icons
    // are ever on screen at once (current item + next-item preview), so this tracks what's currently
    // loaded into each of those two slots to skip redundant CGRAM rewrites when the icon hasn't changed.
    const byte* loadedIcon_[2] = {nullptr, nullptr};
};


#endif //THEMOONFARM_SETTINGSPAGE_H
