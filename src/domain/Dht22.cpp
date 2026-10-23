#include "domain/Dht22.h"

void Dht22::begin() {
    pinMode(pin_, INPUT_PULLUP);
}

int16_t Dht22::waitWhile_(const bool level) const {
    const uint32_t start = micros();
    while (digitalRead(pin_) == level) {
        const uint32_t elapsed = micros() - start;
        if (elapsed > pulseTimeoutUs) {
            return -1;
        }
    }
    return static_cast<int16_t>(micros() - start);
}

void Dht22::noteResult_(const Result result) {
    // Debug log on state changes only (a dead sensor is retried every ~5 s and must not flood Serial).
    if (result != lastResult_) {
        if (result == Result::Ok) {
            Serial.printf("DHT pin %u: recovered after %u failed reads\n", pin_, failStreak_);
        } else {
            Serial.printf("DHT pin %u: read failed - %s\n", pin_, resultText(result));
        }
    }
    failStreak_ = result == Result::Ok ? 0 : (failStreak_ < 0xFFFF ? failStreak_ + 1 : failStreak_);
    lastResult_ = result;
}

bool Dht22::read(float& humidityPercent, float& temperatureC) {
    uint8_t data[5] = {0, 0, 0, 0, 0};

    // Start signal: line low for >= 1 ms, then released so the pull-up brings it high. After a few failed reads in a
    // row, use a much longer low pulse and settle time: a sensor whose internal MCU was knocked off course by a supply
    // glitch (e.g. a relay switching mains) sometimes re-syncs on a long start pulse. It cannot cure a fully latched
    // sensor, which only a power cycle fixes - see Result::StuckLow.
    const bool recovering = failStreak_ >= recoverAfterFails && failStreak_ % recoverAfterFails == 0;
    pinMode(pin_, INPUT_PULLUP);
    delay(recovering ? 20 : 1);
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    if (recovering) {
        delay(20);
    } else {
        delayMicroseconds(1100);
    }
    pinMode(pin_, INPUT_PULLUP);
    // Let the line rise and the sensor start answering, so we begin inside its ~80 us low response pulse.
    delayMicroseconds(55);

    bool ok = true;
    bool answered = false;
    noInterrupts();
    // Sensor answers with an ~80 us low and an ~80 us high pulse, then 40 bits of
    // (~50 us low, 26-28 us high = 0 / ~70 us high = 1).
    ok = waitWhile_(false) >= 0 && waitWhile_(true) >= 0;
    answered = ok;
    for (uint8_t bit = 0; ok && bit < 40; bit++) {
        const int16_t lowUs = waitWhile_(false);
        const int16_t highUs = lowUs < 0 ? -1 : waitWhile_(true);
        if (lowUs < 0 || highUs < 0) {
            ok = false;
            break;
        }
        data[bit / 8] <<= 1;
        if (highUs > lowUs) {
            data[bit / 8] |= 1;
        }
    }
    interrupts();

    if (!ok) {
        // With nothing driving it the line must idle high (pull-up). Low means the sensor itself is holding it: it is
        // latched up and needs its power cycled (a reconnect does exactly that); firmware cannot clear it.
        delayMicroseconds(200);
        const bool stuckLow = digitalRead(pin_) == LOW;
        noteResult_(answered ? Result::MidFrame : (stuckLow ? Result::StuckLow : Result::NoResponse));
        return false;
    }
    if (static_cast<uint8_t>(data[0] + data[1] + data[2] + data[3]) != data[4]) {
        noteResult_(Result::Checksum);
        return false;
    }
    noteResult_(Result::Ok);

    humidityPercent = static_cast<float>((data[0] << 8) | data[1]) * 0.1f;
    float temperature = static_cast<float>(((data[2] & 0x7F) << 8) | data[3]) * 0.1f;
    if (data[2] & 0x80) {
        temperature = -temperature;
    }
    temperatureC = temperature;
    return true;
}

const char* Dht22::resultText(const Result result) {
    switch (result) {
        case Result::Ok: return "ok";
        case Result::NoResponse: return "no response";
        case Result::MidFrame: return "lost mid-frame";
        case Result::Checksum: return "checksum";
        case Result::StuckLow: return "line held low by sensor (latched, needs power cycle)";
    }
    return "?";
}
