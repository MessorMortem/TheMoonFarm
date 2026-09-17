#ifndef THEMOONFARM_MAINSCREEN_H
#define THEMOONFARM_MAINSCREEN_H

#include <pgmspace.h>

#include "ui/Screen.h"
#include "ui/Icons.h"
#include <TimeLib.h>

class MainScreen : public Screen {
public:
    explicit MainScreen(ScreenRenderer &screenRenderer, FarmState& farmState, UiState& uiState)
        : Screen(screenRenderer, farmState, uiState) {
    }

    void loadSymbols() override;

    void enter() override;

    void tick() override;

    void render() override;

    void onUpClick() override;

    void onDownClick() override;

    void onConfirmLongPress() override;

private:
    static uint16_t calcDurationMinutes(uint16_t startMinuteOfDay, uint16_t endMinuteOfDay);
    static uint8_t toHour(uint16_t minuteOfDay);
    static uint8_t toMinute(uint16_t minuteOfDay);
};

#endif //THEMOONFARM_MAINSCREEN_H
