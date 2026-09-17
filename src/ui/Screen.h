#ifndef THEMOONFARM_SCREEN_H
#define THEMOONFARM_SCREEN_H

#include "app/AppState.h"
#include "ui/ScreenRenderer.h"

class Screen {
public:
    explicit Screen(ScreenRenderer& screenRenderer, FarmState& farmState, UiState& uiState)
        : renderer(screenRenderer), farm(farmState), uiState(uiState) {}
    virtual ~Screen() = default;

    virtual void init() {}
    virtual void loadSymbols() {}
    virtual void enter() {}
    virtual void leave() {}

    virtual void tick() {}
    virtual void render() {}

    virtual void onUpPress() {}
    virtual void onDownPress() {}
    virtual void onConfirmPress() {}
    virtual void onCancelPress() {}

    virtual void onUpRelease() {}
    virtual void onDownRelease() {}
    virtual void onConfirmRelease() {}
    virtual void onCancelRelease() {}

    virtual void onUpClick() {}
    virtual void onDownClick() {}
    virtual void onConfirmClick() {}
    virtual void onCancelClick() {}

    virtual void onUpLongPress() {}
    virtual void onDownLongPress() {}
    virtual void onConfirmLongPress() {}
    virtual void onCancelLongPress() {}

    bool takeRequestedScreen(ScreenId& screenId) {
        if (!hasRequestedScreen_) {
            return false;
        }

        screenId = requestedScreen_;
        hasRequestedScreen_ = false;
        return true;
    }

protected:
    void requestScreen(ScreenId screenId) {
        requestedScreen_ = screenId;
        hasRequestedScreen_ = true;
    }

    ScreenRenderer& renderer;
    FarmState& farm;
    UiState& uiState;

private:
    bool hasRequestedScreen_ = false;
    ScreenId requestedScreen_ = ScreenId::Main;
};
#endif //THEMOONFARM_SCREEN_H
