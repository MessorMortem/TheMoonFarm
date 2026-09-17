#ifndef THEMOONFARM_BOARDCONFIG_H
#define THEMOONFARM_BOARDCONFIG_H

#include <Arduino.h>

namespace BoardConfig {
    constexpr uint8_t lcdAddress = 0x27;
    constexpr uint8_t lcdCols = 16;
    constexpr uint8_t lcdRows = 2;

    constexpr uint32_t i2cClockHz = 100000UL;

    constexpr uint32_t fanPwmFrequencyHz = 25000UL;
    constexpr uint8_t fanPwmResolutionBits = 8;
    constexpr uint8_t intakeFanPwmChannel = 0;
    constexpr uint8_t exhaustFanPwmChannel = 1;
    constexpr uint8_t fanPulsesPerRevolution = 2;
    constexpr unsigned long fanRpmSampleIntervalMs = 1000UL;

    constexpr uint8_t soilSensorPowerEnablePin = 32;
    constexpr uint8_t soilSensorAnalogPin = 33;

    constexpr uint8_t dhtIntakePin = 26;
    constexpr uint8_t dhtPlantPin = 25;

    constexpr uint8_t fanIntakePwmPin = 4;
    constexpr uint8_t fanIntakeTachPin = 13;
    constexpr uint8_t fanExhaustPwmPin = 27;
    constexpr uint8_t fanExhaustTachPin = 14;

    constexpr uint8_t humidifierRelayPin = 23;
    constexpr uint8_t lampRelayPin = 19;
    constexpr uint8_t pumpRelayPin = 18;
    constexpr uint8_t relayOnLevel = HIGH;
    constexpr uint8_t relayOffLevel = LOW;

    constexpr uint8_t displaySclPin = 22;
    constexpr uint8_t displaySdaPin = 21;

    constexpr uint8_t clockResetPin = 5;
    constexpr uint8_t clockIoPin = 17;
    constexpr uint8_t clockSclkPin = 16;

    constexpr uint8_t btnConfirmPin = 34;
    constexpr uint8_t btnCancelPin = 35;
    constexpr uint8_t btnUpPin = 39;
    constexpr uint8_t btnDownPin = 36;
}

#endif //THEMOONFARM_BOARDCONFIG_H
