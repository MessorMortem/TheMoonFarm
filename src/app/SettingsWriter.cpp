#include "app/SettingsWriter.h"

#include <ctype.h>

namespace {
constexpr uint8_t maxPercent = 100U;
constexpr uint8_t maxTemperature = 99U;
constexpr uint16_t maxWateringDurationSeconds = 99U;
constexpr uint16_t maxSoilMoistureRaw = 4095U;
constexpr uint16_t maxMinuteOfDay = 1439U;
constexpr uint16_t maxWateringIntervalMinutes = 14399U;
constexpr uint16_t maxUint16 = 65535U;
constexpr uint8_t maxUint8 = 255U;

bool equalsIgnoreCase(const char* left, const char* right) {
    if (left == nullptr || right == nullptr) {
        return false;
    }

    while (*left != '\0' && *right != '\0') {
        if (toupper(static_cast<unsigned char>(*left)) != toupper(static_cast<unsigned char>(*right))) {
            return false;
        }

        left++;
        right++;
    }

    return *left == '\0' && *right == '\0';
}

bool parseBool(const char* text, bool& outValue) {
    if (equalsIgnoreCase(text, "1") || equalsIgnoreCase(text, "true") || equalsIgnoreCase(text, "on")) {
        outValue = true;
        return true;
    }

    if (equalsIgnoreCase(text, "0") || equalsIgnoreCase(text, "false") || equalsIgnoreCase(text, "off")) {
        outValue = false;
        return true;
    }

    return false;
}

bool parseFanClimateLayout(const char* text, FanClimateLayout& outValue) {
    if (equalsIgnoreCase(text, "both") || equalsIgnoreCase(text, "0")) {
        outValue = FanClimateLayout::Both;
        return true;
    }

    if (equalsIgnoreCase(text, "intake") || equalsIgnoreCase(text, "1")) {
        outValue = FanClimateLayout::IntakeOnly;
        return true;
    }

    if (equalsIgnoreCase(text, "exhaust") || equalsIgnoreCase(text, "2")) {
        outValue = FanClimateLayout::ExhaustOnly;
        return true;
    }

    return false;
}

bool parseUint16(const char* text, uint16_t& outValue) {
    if (*text == '\0') {
        return false;
    }

    uint32_t value = 0;
    for (const char* p = text; *p != '\0'; ++p) {
        if (*p < '0' || *p > '9') {
            return false;
        }

        value = (value * 10UL) + static_cast<uint32_t>(*p - '0');
        if (value > maxUint16) {
            return false;
        }
    }

    outValue = static_cast<uint16_t>(value);
    return true;
}

bool parseUint8(const char* text, uint8_t& outValue) {
    uint16_t value = 0;
    if (!parseUint16(text, value) || value > maxUint8) {
        return false;
    }

    outValue = static_cast<uint8_t>(value);
    return true;
}
}

bool applySettingByKeyValue(FarmState& farm, const char* key, const char* value) {
    uint16_t u16Buffer = 0;
    uint8_t u8Buffer = 0;
    bool flag = false;

    if (equalsIgnoreCase(key, "light.start_min")) {
        if (!parseUint16(value, u16Buffer) || u16Buffer > maxMinuteOfDay) {
            return false;
        }
        farm.lightSchedule.startMinuteOfDay = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase(key, "light.end_min")) {
        if (!parseUint16(value, u16Buffer) || u16Buffer > maxMinuteOfDay) {
            return false;
        }
        farm.lightSchedule.endMinuteOfDay = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase(key, "humidity.ctrl")) {
        if (!parseBool(value, flag)) {
            return false;
        }
        farm.climateTargets.humidityControlEnabled = flag;
        return true;
    }

    if (equalsIgnoreCase(key, "humidity.min")) {
        if (!parseUint8(value, u8Buffer) || u8Buffer > maxPercent) {
            return false;
        }
        farm.climateTargets.humidityMinPercent = u8Buffer;
        if (farm.climateTargets.humidityMaxPercent < u8Buffer) {
            farm.climateTargets.humidityMaxPercent = u8Buffer;
        }
        return true;
    }

    if (equalsIgnoreCase(key, "humidity.max")) {
        if (!parseUint8(value, u8Buffer) || u8Buffer > maxPercent) {
            return false;
        }
        farm.climateTargets.humidityMaxPercent = u8Buffer;
        if (farm.climateTargets.humidityMinPercent > u8Buffer) {
            farm.climateTargets.humidityMinPercent = u8Buffer;
        }
        return true;
    }

    if (equalsIgnoreCase(key, "temperature.ctrl")) {
        if (!parseBool(value, flag)) {
            return false;
        }
        farm.climateTargets.temperatureControlEnabled = flag;
        return true;
    }

    if (equalsIgnoreCase(key, "temperature.min_c")) {
        if (!parseUint8(value, u8Buffer) || u8Buffer > maxTemperature) {
            return false;
        }
        farm.climateTargets.temperatureMinC = u8Buffer;
        if (farm.climateTargets.temperatureMaxC < u8Buffer) {
            farm.climateTargets.temperatureMaxC = u8Buffer;
        }
        return true;
    }

    if (equalsIgnoreCase(key, "temperature.max_c")) {
        if (!parseUint8(value, u8Buffer) || u8Buffer > maxTemperature) {
            return false;
        }
        farm.climateTargets.temperatureMaxC = u8Buffer;
        if (farm.climateTargets.temperatureMinC > u8Buffer) {
            farm.climateTargets.temperatureMinC = u8Buffer;
        }
        return true;
    }

    if (equalsIgnoreCase(key, "watering.enabled")) {
        if (!parseBool(value, flag)) {
            return false;
        }
        farm.watering.enabled = flag;
        return true;
    }

    if (equalsIgnoreCase(key, "watering.interval_min")) {
        if (!parseUint16(value, u16Buffer) || u16Buffer > maxWateringIntervalMinutes) {
            return false;
        }
        farm.watering.intervalMinutes = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase(key, "watering.duration_s")) {
        if (!parseUint16(value, u16Buffer) || u16Buffer > maxWateringDurationSeconds) {
            return false;
        }
        farm.watering.durationSeconds = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase(key, "soil.interval_s")) {
        if (!parseUint16(value, u16Buffer)) {
            return false;
        }
        farm.soilMoistureSettings.pollIntervalSeconds = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase(key, "soil.threshold_raw")) {
        if (!parseUint16(value, u16Buffer) || u16Buffer > maxSoilMoistureRaw) {
            return false;
        }
        farm.soilMoistureSettings.dryThresholdRaw = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase(key, "soil.delay_s")) {
        if (!parseUint16(value, u16Buffer)) {
            return false;
        }
        farm.soilMoistureSettings.dryTriggerDelaySeconds = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase(key, "manual_fan.intake_duty")) {
        if (!parseUint8(value, u8Buffer) || u8Buffer > maxPercent) {
            return false;
        }
        farm.manualFan.intakeDuty = u8Buffer;
        return true;
    }

    if (equalsIgnoreCase(key, "manual_fan.exhaust_duty")) {
        if (!parseUint8(value, u8Buffer) || u8Buffer > maxPercent) {
            return false;
        }
        farm.manualFan.exhaustDuty = u8Buffer;
        return true;
    }

    if (equalsIgnoreCase(key, "fan.climate_fans")) {
        FanClimateLayout layout = FanClimateLayout::Both;
        if (!parseFanClimateLayout(value, layout)) {
            return false;
        }
        farm.fanControl.climateFans = layout;
        return true;
    }

    return false;
}
