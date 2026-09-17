#ifndef THEMOONFARM_REPEATADJUSTABLESCREEN_H
#define THEMOONFARM_REPEATADJUSTABLESCREEN_H

#include "core/AdjustmentRepeat.h"
#include "ui/Screen.h"

// Base for screens that adjust a cursor-selected value via Up/Down, with press-and-hold auto-repeat
// (see AdjustmentRepeat). Provides only the mechanical button-to-repeat wiring shared by every such
// screen; field selection, layout, and value semantics are entirely up to the subclass.
class RepeatAdjustableScreen : public Screen {
public:
    explicit RepeatAdjustableScreen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
        : Screen(screenRenderer, farmState, uiState) {
    }

    void tick() override {
        const int8_t delta = repeat_.consume(millis());
        if (delta != 0) {
            applyDelta_(delta);
        }
    }

    void onUpPress() override {
        if (isCurrentFieldRepeatable()) {
            repeat_.start(-1);
        }
    }

    void onDownPress() override {
        if (isCurrentFieldRepeatable()) {
            repeat_.start(1);
        }
    }

    void onUpRelease() override {
        repeat_.stop(-1);
    }

    void onDownRelease() override {
        repeat_.stop(1);
    }

    void onUpClick() override {
        applyDelta_(-1);
    }

    void onDownClick() override {
        applyDelta_(1);
    }

protected:
    // Override to return false for a field that shouldn't auto-repeat on press-and-hold (e.g. a
    // boolean on/off field, where holding Up/Down should not keep flipping it). Defaults to always
    // repeatable, which is correct for plain numeric/wrapping fields.
    virtual bool isCurrentFieldRepeatable() const { return true; }

    virtual void applyDelta_(int8_t delta) = 0;

    AdjustmentRepeat repeat_;
};

#endif //THEMOONFARM_REPEATADJUSTABLESCREEN_H
