#ifndef THEMOONFARM_HUMIDITYSETSCREEN_H
#define THEMOONFARM_HUMIDITYSETSCREEN_H

#include "ui/RepeatAdjustableScreen.h"
#include "ui/Icons.h"

class HumiditySetScreen : public RepeatAdjustableScreen {
public:
    explicit HumiditySetScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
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
        Min = 1,
        Max = 2,
    };

    static uint8_t clampValue_(int16_t value);
    void applyDelta_(int8_t delta) override;
    bool isCurrentFieldRepeatable() const override;
    void save_() const;
    const char* fieldLabel_() const;

    Field selectedField_ = Field::Enabled;
    bool enabled_ = false;
    uint8_t min_ = 0;
    uint8_t max_ = 0;
};

#endif //THEMOONFARM_HUMIDITYSETSCREEN_H
