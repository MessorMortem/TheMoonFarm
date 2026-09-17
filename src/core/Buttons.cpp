#include "core/Buttons.h"

#include "app/BoardConfig.h"

Buttons::Buttons() : nextId_(1), buttons_{}, handlers_{} {
}

void Buttons::init() {
    const unsigned long now = millis();

    for (auto &button: buttons_) {
        if (!button.used) {
            break;
        }

        pinMode(button.pin, INPUT);

        bool pressed = digitalRead(button.pin) == LOW;

        button.lastRead = pressed;
        button.lastPressed = pressed;
        button.longPressFired = false;
        button.lastDebounceTime = now;
        button.pressedAt = pressed ? now : 0;
    }
}

void Buttons::pullEvents() {
    const unsigned long now = millis();

    for (auto &button: buttons_) {
        if (!button.used) {
            break;
        }

        const bool currentRead = digitalRead(button.pin) == LOW;

        if (currentRead != button.lastRead) {
            button.lastRead = currentRead;
            button.lastDebounceTime = now;
        }

        if (now - button.lastDebounceTime < BUTTONS_DEBOUNCE_MS) {
            continue;
        }

        if (button.lastPressed != button.lastRead) {
            button.lastPressed = button.lastRead;

            if (button.lastPressed) {
                button.pressedAt = now;
                button.longPressFired = false;
                emitEvent_(button.pin, PRESS);
            } else {
                emitEvent_(button.pin, RELEASE);

                if (!button.longPressFired) {
                    emitEvent_(button.pin, CLICK);
                }
            }
        }

        if (button.lastPressed &&
            !button.longPressFired &&
            now - button.pressedAt >= BUTTONS_LONG_PRESS_MS
        ) {
            button.longPressFired = true;
            emitEvent_(button.pin, LONG_PRESS);
        }
    }
}

bool Buttons::addButton(uint8_t pin) {
    if (findButton_(pin) != nullptr) {
        return true;
    }

    for (auto &button: buttons_) {
        if (!button.used) {
            button.used = true;
            button.pin = pin;

            return true;
        }
    }

    return false;
}

Buttons::HandlerId Buttons::on(uint8_t pin, ButtonEventType type, ButtonEventHandler handler) {
    if (handler == nullptr) {
        return 0;
    }

    if (findButton_(pin) == nullptr) {
        if (!addButton(pin)) {
            return 0;
        }
    }

    for (auto &existingHandler: handlers_) {
        if (!existingHandler.used) {
            existingHandler.used = true;
            existingHandler.id = nextId_++;
            existingHandler.pin = pin;
            existingHandler.type = type;
            existingHandler.context = nullptr;
            existingHandler.handler = handler;
            existingHandler.handlerWithContext = nullptr;

            return existingHandler.id;
        }
    }

    return 0;
}

Buttons::HandlerId Buttons::on(uint8_t pin, ButtonEventType type, void* context, ButtonEventHandlerWithContext handler) {
    if (handler == nullptr) {
        return 0;
    }

    if (findButton_(pin) == nullptr) {
        if (!addButton(pin)) {
            return 0;
        }
    }

    for (auto &existingHandler: handlers_) {
        if (!existingHandler.used) {
            existingHandler.used = true;
            existingHandler.id = nextId_++;
            existingHandler.pin = pin;
            existingHandler.type = type;
            existingHandler.context = context;
            existingHandler.handler = nullptr;
            existingHandler.handlerWithContext = handler;

            return existingHandler.id;
        }
    }

    return 0;
}

bool Buttons::off(HandlerId id) {
    for (auto &handler: handlers_) {
        if (handler.used && handler.id == id) {
            handler.used = false;
            handler.context = nullptr;
            handler.handler = nullptr;
            handler.handlerWithContext = nullptr;

            return true;
        }
    }

    return false;
}

Buttons::ButtonState *Buttons::findButton_(uint8_t pin) {
    for (auto &button: buttons_) {
        if (button.used && button.pin == pin) {
            return &button;
        }
    }

    return nullptr;
}

void Buttons::emitEvent_(uint8_t pin, ButtonEventType type) {
    for (const auto &handler: handlers_) {
        if (!handler.used || handler.pin != pin || handler.type != type) {
            continue;
        }

        if (handler.handler != nullptr) {
            handler.handler(pin, type);
            continue;
        }

        if (handler.handlerWithContext != nullptr) {
            handler.handlerWithContext(handler.context, pin, type);
        }
    }
}
