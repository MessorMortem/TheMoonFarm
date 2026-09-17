#ifndef THEMOONFARM_LIGHTINTERVALSCREEN_H
#define THEMOONFARM_LIGHTINTERVALSCREEN_H

#include "ui/RepeatAdjustableScreen.h"
#include "ui/Icons.h"

class LightIntervalScreen : public RepeatAdjustableScreen {
public:
    explicit LightIntervalScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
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
        StartHour = 0,
        StartMinute = 1,
        EndHour = 2,
        EndMinute = 3,
    };

    static uint8_t hourFromMinuteOfDay_(uint16_t minuteOfDay);
    static uint8_t minuteFromMinuteOfDay_(uint16_t minuteOfDay);
    static uint16_t minuteOfDayFromParts_(uint8_t hour, uint8_t minute);

    void applyDelta_(int8_t delta) override;
    void save_() const;

    Field selectedField_ = Field::StartHour;
    uint8_t startHour_ = 0;
    uint8_t startMinute_ = 0;
    uint8_t endHour_ = 0;
    uint8_t endMinute_ = 0;
    ScreenRenderer::Blinking startHourBlink_{};
    ScreenRenderer::Blinking startMinuteBlink_{};
    ScreenRenderer::Blinking endHourBlink_{};
    ScreenRenderer::Blinking endMinuteBlink_{};
    const ScreenRenderer::Blinking* activeBlink_ = nullptr;
};

#endif //THEMOONFARM_LIGHTINTERVALSCREEN_H
