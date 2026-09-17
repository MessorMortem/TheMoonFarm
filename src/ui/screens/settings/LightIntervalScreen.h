#ifndef THEMOONFARM_LIGHTINTERVALSCREEN_H
#define THEMOONFARM_LIGHTINTERVALSCREEN_H

#include "core/AdjustmentRepeat.h"
#include "ui/Screen.h"
#include "ui/Icons.h"

class LightIntervalScreen : public Screen {
public:
    explicit LightIntervalScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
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
        StartHour = 0,
        StartMinute = 1,
        EndHour = 2,
        EndMinute = 3,
    };

    static uint8_t hourFromMinuteOfDay_(uint16_t minuteOfDay);
    static uint8_t minuteFromMinuteOfDay_(uint16_t minuteOfDay);
    static uint16_t minuteOfDayFromParts_(uint8_t hour, uint8_t minute);

    void applyDelta_(int8_t delta);
    void save_() const;

    AdjustmentRepeat repeat_;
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
