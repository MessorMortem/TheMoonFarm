#ifndef THEMOONFARM_WATERINGSETSCREEN_H
#define THEMOONFARM_WATERINGSETSCREEN_H

#include "ui/RepeatAdjustableScreen.h"
#include "ui/Icons.h"

class WateringSetScreen : public RepeatAdjustableScreen {
public:
    explicit WateringSetScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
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
        Enabled = 0,
        IntervalDay = 1,
        IntervalHour = 2,
        IntervalMinute = 3,
        DurationSeconds = 4,
    };

    static uint8_t wrapValue_(uint8_t value, int8_t delta, uint8_t maxExclusive);
    static uint16_t clampDuration_(int16_t value);
    static uint8_t dayFromIntervalMinutes_(uint16_t intervalMinutes);
    static uint8_t hourFromIntervalMinutes_(uint16_t intervalMinutes);
    static uint8_t minuteFromIntervalMinutes_(uint16_t intervalMinutes);

    void applyDelta_(int8_t delta) override;
    bool isCurrentFieldRepeatable() const override;
    void save_() const;
    ScreenRenderer::Blinking headerBlink_() const;

    Field selectedField_ = Field::Enabled;
    bool enabled_ = false;
    uint8_t intervalDay_ = 0;
    uint8_t intervalHour_ = 0;
    uint8_t intervalMinute_ = 0;
    uint16_t durationSeconds_ = 0;
    ScreenRenderer::Blinking intervalDayBlink_{};
    ScreenRenderer::Blinking intervalHourBlink_{};
    ScreenRenderer::Blinking intervalMinuteBlink_{};
    ScreenRenderer::Blinking durationBlink_{};
    const ScreenRenderer::Blinking* activeValueBlink_ = nullptr;
};

#endif //THEMOONFARM_WATERINGSETSCREEN_H
