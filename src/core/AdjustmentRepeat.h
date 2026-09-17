#ifndef THEMOONFARM_ADJUSTMENTREPEAT_H
#define THEMOONFARM_ADJUSTMENTREPEAT_H

#include <Arduino.h>

class AdjustmentRepeat {
public:
    void start(int8_t direction) {
        if (direction == 0) {
            return;
        }

        active_ = true;
        direction_ = direction > 0 ? 1 : -1;
        startedAt_ = millis();
        lastStepAt_ = startedAt_;
    }

    void stop(int8_t direction) {
        if (!active_) {
            return;
        }

        const int8_t normalizedDirection = direction > 0 ? 1 : -1;
        if (normalizedDirection != direction_) {
            return;
        }

        active_ = false;
        direction_ = 0;
    }

    int8_t consume(unsigned long now) {
        if (!active_) {
            return 0;
        }

        const unsigned long heldFor = now - startedAt_;
        const unsigned long interval = heldFor >= accelerationThresholdMs_ ? fastIntervalMs_ : repeatIntervalMs_;
        if (heldFor < initialDelayMs_ || now - lastStepAt_ < interval) {
            return 0;
        }

        lastStepAt_ = now;
        return direction_;
    }

private:
    static constexpr unsigned long initialDelayMs_ = 450UL;
    static constexpr unsigned long repeatIntervalMs_ = 180UL;
    static constexpr unsigned long accelerationThresholdMs_ = 1800UL;
    static constexpr unsigned long fastIntervalMs_ = 70UL;

    bool active_ = false;
    int8_t direction_ = 0;
    unsigned long startedAt_ = 0;
    unsigned long lastStepAt_ = 0;
};

#endif //THEMOONFARM_ADJUSTMENTREPEAT_H
