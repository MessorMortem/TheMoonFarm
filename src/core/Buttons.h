#ifndef THEMOONFARM_BUTTONS_H
#define THEMOONFARM_BUTTONS_H

#include <Arduino.h>

#ifndef BUTTONS_MAX_BUTTONS
#define BUTTONS_MAX_BUTTONS 8
#endif

#ifndef BUTTONS_MAX_HANDLERS
#define BUTTONS_MAX_HANDLERS 16
#endif

#ifndef BUTTONS_DEBOUNCE_MS
#define BUTTONS_DEBOUNCE_MS 50UL
#endif

#ifndef BUTTONS_LONG_PRESS_MS
#define BUTTONS_LONG_PRESS_MS 800UL
#endif

#if BUTTONS_MAX_BUTTONS <= 0
#error "BUTTONS_MAX_BUTTONS must be greater than 0"
#endif

#if BUTTONS_MAX_HANDLERS <= 0
#error "BUTTONS_MAX_HANDLERS must be greater than 0"
#endif

#if BUTTONS_DEBOUNCE_MS <= 0
#error "BUTTONS_DEBOUNCE_MS must be greater than 0"
#endif

#if BUTTONS_LONG_PRESS_MS <= 0
#error "BUTTONS_LONG_PRESS_MS must be greater than 0"
#endif

class Buttons {
public:
    enum ButtonEventType {
        PRESS,
        RELEASE,
        CLICK,
        LONG_PRESS
    };

    typedef void (* ButtonEventHandler)(uint8_t pin, ButtonEventType eventType);
    typedef void (* ButtonEventHandlerWithContext)(void* context, uint8_t pin, ButtonEventType eventType);
    typedef uint16_t HandlerId;

    explicit Buttons();

    void init();

    void pullEvents();

    bool addButton(uint8_t pin);

    HandlerId on(uint8_t pin, ButtonEventType type, ButtonEventHandler handler);
    HandlerId on(uint8_t pin, ButtonEventType type, void* context, ButtonEventHandlerWithContext handler);

    HandlerId onPress(uint8_t pin, ButtonEventHandler handler) {
        return on(pin, PRESS, handler);
    }

    HandlerId onPress(uint8_t pin, void* context, ButtonEventHandlerWithContext handler) {
        return on(pin, PRESS, context, handler);
    }

    HandlerId onRelease(uint8_t pin, ButtonEventHandler handler) {
        return on(pin, RELEASE, handler);
    }

    HandlerId onRelease(uint8_t pin, void* context, ButtonEventHandlerWithContext handler) {
        return on(pin, RELEASE, context, handler);
    }

    HandlerId onClick(uint8_t pin, ButtonEventHandler handler) {
        return on(pin, CLICK, handler);
    }

    HandlerId onClick(uint8_t pin, void* context, ButtonEventHandlerWithContext handler) {
        return on(pin, CLICK, context, handler);
    }

    HandlerId onLongPress(uint8_t pin, ButtonEventHandler handler) {
        return on(pin, LONG_PRESS, handler);
    }

    HandlerId onLongPress(uint8_t pin, void* context, ButtonEventHandlerWithContext handler) {
        return on(pin, LONG_PRESS, context, handler);
    }

    bool off(HandlerId id);
private:
    struct ButtonState {
        uint8_t pin;
        bool used;

        bool lastRead;
        bool lastPressed;
        bool longPressFired;

        unsigned long pressedAt;
        unsigned long lastDebounceTime;
    };

    struct HandlerEntry {
        bool used;
        HandlerId id;
        uint8_t pin;
        ButtonEventType type;
        void* context;
        ButtonEventHandler handler;
        ButtonEventHandlerWithContext handlerWithContext;
    };

    HandlerId nextId_;

    ButtonState buttons_[BUTTONS_MAX_BUTTONS];
    HandlerEntry handlers_[BUTTONS_MAX_HANDLERS];

    ButtonState* findButton_(uint8_t pin);

    void emitEvent_(uint8_t pin, ButtonEventType type);
};


#endif //THEMOONFARM_BUTTONS_H
