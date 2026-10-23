#pragma once

#include <Arduino.h>

// Minimal DHT22 reader. Replaces the Adafruit DHT library, whose bit loop has no early exit: with the data line stuck
// mid-frame it spins ~80 pulse timeouts (tens of ms each on ESP32) with interrupts disabled, which trips the
// interrupt watchdog (INT_WDT) and resets the device. Here every pulse has a short timeout and the first miss aborts
// the read, so interrupts are never off for more than one legitimate frame (~5 ms).
class Dht22 {
public:
    explicit Dht22(const uint8_t pin) : pin_(pin) {}

    void begin();

    // Why the last read failed. NoResponse = the sensor never answered (unplugged / dead / loose wire);
    // MidFrame = it answered and then went silent (noise, marginal contact); Checksum = complete but corrupted frame.
    enum class Result : uint8_t { Ok, NoResponse, MidFrame, Checksum, StuckLow };

    // Returns false on any failure (see lastResult()); outputs are untouched then.
    bool read(float& humidityPercent, float& temperatureC);
    Result lastResult() const { return lastResult_; }

    static const char* resultText(Result result);

private:
    static constexpr uint16_t pulseTimeoutUs = 150;
    static constexpr uint16_t recoverAfterFails = 3;

    // Busy-waits while the line stays at `level`; returns the elapsed microseconds or -1 on timeout.
    int16_t waitWhile_(bool level) const;

    void noteResult_(Result result);

    uint8_t pin_;
    Result lastResult_ = Result::Ok;
    uint16_t failStreak_ = 0;
};
