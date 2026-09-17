#ifndef THEMOONFARM_ERRORCODES_H
#define THEMOONFARM_ERRORCODES_H

#include <Arduino.h>
#include <pgmspace.h>

enum class ErrorCode : uint8_t {
    None = 0,
    DhtIntakeReadFailed = 1,
    DhtPlantReadFailed = 2,
    DhtIntakeImplausible = 3,
    DhtPlantImplausible = 4,
    HumidifierUnderperformance = 5,
    TemperatureLowOutOfRangePersistent = 6,
    TemperatureHighOutOfRangePersistent = 7,
    FanIntakeCannotStop = 8,
    FanExhaustCannotStop = 9,
};

inline void errorCodeToText(const ErrorCode code, char* outBuffer, const uint8_t outBufferSize) {
    if (outBuffer == nullptr || outBufferSize == 0) {
        return;
    }

    static const char TXT_UNKNOWN[] PROGMEM = "UNKNOWN ERROR";
    static const char TXT_NONE[] PROGMEM = "NO ERROR";
    static const char TXT_DHT_INTAKE[] PROGMEM = "INTAKE DHT SENSOR COMMUNICATION FAILURE";
    static const char TXT_DHT_PLANT[] PROGMEM = "PLANT DHT SENSOR COMMUNICATION FAILURE";
    static const char TXT_DHT_INTAKE_IMPL[] PROGMEM = "INTAKE AIRFLOW DHT PLAUSIBILITY FAILURE";
    static const char TXT_DHT_PLANT_IMPL[] PROGMEM = "PLANT DHT PLAUSIBILITY FAILURE";
    static const char TXT_HUMID_LOW[] PROGMEM = "HUMIDIFIER PERFORMANCE INSUFFICIENT";
    static const char TXT_TEMP_LOW_STUCK[] PROGMEM = "TEMPERATURE BELOW TARGET FOR EXTENDED PERIOD";
    static const char TXT_TEMP_HIGH_STUCK[] PROGMEM = "TEMPERATURE ABOVE TARGET FOR EXTENDED PERIOD";
    static const char TXT_FAN_IN_NO_STOP[] PROGMEM = "INTAKE FAN FAILURE - NO RPM FEEDBACK";
    static const char TXT_FAN_OUT_NO_STOP[] PROGMEM = "EXHAUST FAN FAILURE - NO RPM FEEDBACK";

    const char* textPtr = TXT_UNKNOWN;
    switch (code) {
        case ErrorCode::None:
            textPtr = TXT_NONE;
            break;
        case ErrorCode::DhtIntakeReadFailed:
            textPtr = TXT_DHT_INTAKE;
            break;
        case ErrorCode::DhtPlantReadFailed:
            textPtr = TXT_DHT_PLANT;
            break;
        case ErrorCode::DhtIntakeImplausible:
            textPtr = TXT_DHT_INTAKE_IMPL;
            break;
        case ErrorCode::DhtPlantImplausible:
            textPtr = TXT_DHT_PLANT_IMPL;
            break;
        case ErrorCode::HumidifierUnderperformance:
            textPtr = TXT_HUMID_LOW;
            break;
        case ErrorCode::TemperatureLowOutOfRangePersistent:
            textPtr = TXT_TEMP_LOW_STUCK;
            break;
        case ErrorCode::TemperatureHighOutOfRangePersistent:
            textPtr = TXT_TEMP_HIGH_STUCK;
            break;
        case ErrorCode::FanIntakeCannotStop:
            textPtr = TXT_FAN_IN_NO_STOP;
            break;
        case ErrorCode::FanExhaustCannotStop:
            textPtr = TXT_FAN_OUT_NO_STOP;
            break;
        default:
            textPtr = TXT_UNKNOWN;
            break;
    }

    strncpy_P(outBuffer, textPtr, outBufferSize - 1);
    outBuffer[outBufferSize - 1] = '\0';
}

#endif //THEMOONFARM_ERRORCODES_H
