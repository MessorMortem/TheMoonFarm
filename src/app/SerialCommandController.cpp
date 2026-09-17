#include "app/SerialCommandController.h"

#include <ctype.h>
#include <string.h>

#include "app/ErrorCodes.h"
#include "app/ErrorLog.h"

namespace {
constexpr uint8_t maxPercent = 100U;
constexpr uint8_t maxTemperature = 99U;
constexpr uint8_t maxWateringDurationSeconds = 99U;
constexpr uint16_t maxSoilMoistureRaw = 4095U;
constexpr uint16_t maxMinuteOfDay = 1439U;
constexpr uint16_t maxWateringIntervalMinutes = 14399U;
constexpr uint16_t maxUint16 = 65535U;
constexpr uint8_t maxUint8 = 255U;
constexpr uint8_t errorTextBufferSize = 64U;
}

SerialCommandController::SerialCommandController(FarmState& farmState)
    : farm_(farmState) {
}

void SerialCommandController::init() {
}

void SerialCommandController::tick() {
    while (Serial.available() > 0) {
        const int rawValue = Serial.read();
        if (rawValue < 0) {
            return;
        }

        const char inputChar = static_cast<char>(rawValue);
        consumeChar_(inputChar);
    }
}

void SerialCommandController::consumeChar_(const char inputChar) {
    if (inputChar == '\r' || inputChar == '\n') {
        finalizeLine_();
        return;
    }

    if (discardUntilEol_) {
        return;
    }

    if (isspace(static_cast<unsigned char>(inputChar)) != 0) {
        handleToken_();
        return;
    }

    if (tokenLength_ >= tokenBufferSize_ - 1) {
        Serial.println(F("ERR token_too_long"));
        Serial.println(F("END"));
        enterDiscardMode_();
        return;
    }

    tokenBuffer_[tokenLength_++] = inputChar;
    hasToken_ = true;
}

void SerialCommandController::handleToken_() {
    if (!hasToken_) {
        return;
    }

    tokenBuffer_[tokenLength_] = '\0';
    hasToken_ = false;
    tokenLength_ = 0;

    if (handleCommandToken_()) {
        return;
    }
    if (handleReadScopeToken_()) {
        return;
    }
    if (handleWriteScopeToken_()) {
        return;
    }
    if (handleWriteSettingKeyToken_()) {
        return;
    }
    if (handleWriteSettingValueToken_()) {
        return;
    }
    if (handleWriteErrorActionToken_()) {
        return;
    }
    if (handleWriteErrorCodeToken_()) {
        return;
    }

    commandHandled_ = true;
    parseStage_ = ParseStage::Done;
}

bool SerialCommandController::handleCommandToken_() {
    if (parseStage_ != ParseStage::Command) {
        return false;
    }

    if (equalsIgnoreCase_(tokenBuffer_, "PING")) {
        Serial.println(F("OK PONG"));
        Serial.println(F("END"));
        commandHandled_ = true;
        parseStage_ = ParseStage::Done;
        return true;
    }

    if (equalsIgnoreCase_(tokenBuffer_, "HELP")) {
        printHelp_();
        commandHandled_ = true;
        parseStage_ = ParseStage::Done;
        return true;
    }

    if (equalsIgnoreCase_(tokenBuffer_, "READ")) {
        commandKind_ = CommandKind::Read;
        parseStage_ = ParseStage::ReadScope;
        return true;
    }

    if (equalsIgnoreCase_(tokenBuffer_, "WRITE")) {
        commandKind_ = CommandKind::Write;
        parseStage_ = ParseStage::WriteScope;
        return true;
    }

    printUnknownCommand_();
    commandHandled_ = true;
    enterDiscardMode_();
    return true;
}

bool SerialCommandController::handleReadScopeToken_() {
    if (parseStage_ != ParseStage::ReadScope || commandKind_ != CommandKind::Read) {
        return false;
    }

    processRead_(tokenBuffer_);
    commandHandled_ = true;
    parseStage_ = ParseStage::Done;
    return true;
}

bool SerialCommandController::handleWriteScopeToken_() {
    if (parseStage_ != ParseStage::WriteScope || commandKind_ != CommandKind::Write) {
        return false;
    }

    if (equalsIgnoreCase_(tokenBuffer_, "SETTINGS")) {
        writeScope_ = WriteScope::Settings;
        parseStage_ = ParseStage::WriteSettingKey;
        return true;
    }

    if (equalsIgnoreCase_(tokenBuffer_, "ERRORS")) {
        writeScope_ = WriteScope::Errors;
        parseStage_ = ParseStage::WriteErrorAction;
        return true;
    }

    Serial.println(F("ERR unknown_write_scope"));
    Serial.println(F("END"));
    commandHandled_ = true;
    enterDiscardMode_();
    return true;
}

bool SerialCommandController::handleWriteSettingKeyToken_() {
    if (parseStage_ != ParseStage::WriteSettingKey || writeScope_ != WriteScope::Settings) {
        return false;
    }

    strncpy(writeSettingKey_, tokenBuffer_, tokenBufferSize_ - 1);
    writeSettingKey_[tokenBufferSize_ - 1] = '\0';
    parseStage_ = ParseStage::WriteSettingValue;
    return true;
}

bool SerialCommandController::handleWriteSettingValueToken_() {
    if (parseStage_ != ParseStage::WriteSettingValue || writeScope_ != WriteScope::Settings) {
        return false;
    }

    strncpy(writeSettingValue_, tokenBuffer_, tokenBufferSize_ - 1);
    writeSettingValue_[tokenBufferSize_ - 1] = '\0';
    processWriteSetting_();
    commandHandled_ = true;
    parseStage_ = ParseStage::Done;
    return true;
}

bool SerialCommandController::handleWriteErrorActionToken_() {
    if (parseStage_ != ParseStage::WriteErrorAction || writeScope_ != WriteScope::Errors) {
        return false;
    }

    strncpy(writeErrorAction_, tokenBuffer_, tokenBufferSize_ - 1);
    writeErrorAction_[tokenBufferSize_ - 1] = '\0';

    if (equalsIgnoreCase_(writeErrorAction_, "CLEAR_CODE")) {
        parseStage_ = ParseStage::WriteErrorCode;
        return true;
    }

    processWriteErrors_();
    commandHandled_ = true;
    parseStage_ = ParseStage::Done;
    return true;
}

bool SerialCommandController::handleWriteErrorCodeToken_() {
    if (parseStage_ != ParseStage::WriteErrorCode || writeScope_ != WriteScope::Errors) {
        return false;
    }

    strncpy(writeSettingValue_, tokenBuffer_, tokenBufferSize_ - 1);
    writeSettingValue_[tokenBufferSize_ - 1] = '\0';
    processWriteErrors_();
    commandHandled_ = true;
    parseStage_ = ParseStage::Done;
    return true;
}

void SerialCommandController::finalizeLine_() {
    if (discardUntilEol_) {
        resetParser_();
        return;
    }

    handleToken_();

    if (!commandHandled_) {
        if (commandKind_ == CommandKind::Read && parseStage_ == ParseStage::ReadScope) {
            processRead_("ALL");
        } else if (commandKind_ == CommandKind::Write) {
            Serial.println(F("ERR invalid_write_syntax"));
            Serial.println(F("END"));
        } else if (parseStage_ != ParseStage::Done) {
            printUnknownCommand_();
        }
    }

    resetParser_();
}

void SerialCommandController::resetParser_() {
    tokenLength_ = 0;
    hasToken_ = false;
    discardUntilEol_ = false;
    parseStage_ = ParseStage::Command;
    commandKind_ = CommandKind::Unknown;
    writeScope_ = WriteScope::Unknown;
    commandHandled_ = false;
    tokenBuffer_[0] = '\0';
    writeSettingKey_[0] = '\0';
    writeSettingValue_[0] = '\0';
    writeErrorAction_[0] = '\0';
}

void SerialCommandController::enterDiscardMode_() {
    discardUntilEol_ = true;
}

void SerialCommandController::processRead_(const char* scope) {
    if (equalsIgnoreCase_(scope, "ALL")) {
        printReadAll_();
        return;
    }

    if (equalsIgnoreCase_(scope, "SETTINGS")) {
        Serial.println(F("OK READ SETTINGS"));
        printReadSettings_();
        Serial.println(F("END"));
        return;
    }

    if (equalsIgnoreCase_(scope, "SENSORS")) {
        Serial.println(F("OK READ SENSORS"));
        printReadSensors_();
        Serial.println(F("END"));
        return;
    }

    if (equalsIgnoreCase_(scope, "ACTUATORS")) {
        Serial.println(F("OK READ ACTUATORS"));
        printReadActuators_();
        Serial.println(F("END"));
        return;
    }

    if (equalsIgnoreCase_(scope, "ERRORS")) {
        Serial.println(F("OK READ ERRORS"));
        printReadErrors_();
        Serial.println(F("END"));
        return;
    }

    Serial.println(F("ERR unknown_read_scope"));
    Serial.println(F("END"));
}

void SerialCommandController::printHelp_() const {
    Serial.println(F("OK HELP"));
    Serial.println(F("CMD PING"));
    Serial.println(F("CMD HELP"));
    Serial.println(F("CMD READ ALL"));
    Serial.println(F("CMD READ SETTINGS"));
    Serial.println(F("CMD READ SENSORS"));
    Serial.println(F("CMD READ ACTUATORS"));
    Serial.println(F("CMD READ ERRORS"));
    Serial.println(F("CMD WRITE SETTINGS <key> <value>"));
    Serial.println(F("CMD WRITE ERRORS CLEAR_ALL"));
    Serial.println(F("CMD WRITE ERRORS CLEAR_PRESENT"));
    Serial.println(F("CMD WRITE ERRORS CLEAR_CODE <code>"));
    Serial.println(F("END"));
}

void SerialCommandController::printReadAll_() const {
    Serial.println(F("OK READ ALL"));
    printReadSettings_();
    printReadSensors_();
    printReadActuators_();
    printReadErrors_();
    Serial.println(F("END"));
}

void SerialCommandController::printReadSettings_() const {
    Serial.println(F("DATA SETTINGS"));
    Serial.print(F("light.start_min="));
    Serial.println(farm_.lightSchedule.startMinuteOfDay);
    Serial.print(F("light.end_min="));
    Serial.println(farm_.lightSchedule.endMinuteOfDay);

    Serial.print(F("humidity.ctrl="));
    Serial.println(farm_.climateTargets.humidityControlEnabled ? 1 : 0);
    Serial.print(F("humidity.min="));
    Serial.println(farm_.climateTargets.humidityMinPercent);
    Serial.print(F("humidity.max="));
    Serial.println(farm_.climateTargets.humidityMaxPercent);

    Serial.print(F("temperature.ctrl="));
    Serial.println(farm_.climateTargets.temperatureControlEnabled ? 1 : 0);
    Serial.print(F("temperature.min_c="));
    Serial.println(farm_.climateTargets.temperatureMinC);
    Serial.print(F("temperature.max_c="));
    Serial.println(farm_.climateTargets.temperatureMaxC);

    Serial.print(F("watering.enabled="));
    Serial.println(farm_.watering.enabled ? 1 : 0);
    Serial.print(F("watering.interval_min="));
    Serial.println(farm_.watering.intervalMinutes);
    Serial.print(F("watering.duration_s="));
    Serial.println(farm_.watering.durationSeconds);

    Serial.print(F("soil.interval_s="));
    Serial.println(farm_.soilMoistureSettings.pollIntervalSeconds);
    Serial.print(F("soil.threshold_raw="));
    Serial.println(farm_.soilMoistureSettings.dryThresholdRaw);
    Serial.print(F("soil.delay_s="));
    Serial.println(farm_.soilMoistureSettings.dryTriggerDelaySeconds);

    Serial.print(F("manual_fan.intake_duty="));
    Serial.println(farm_.manualFan.intakeDuty);
    Serial.print(F("manual_fan.exhaust_duty="));
    Serial.println(farm_.manualFan.exhaustDuty);
}

void SerialCommandController::printReadSensors_() const {
    Serial.println(F("DATA SENSORS"));

    Serial.print(F("intake.valid="));
    Serial.println(farm_.intakeClimate.isValid ? 1 : 0);
    Serial.print(F("intake.temp_c="));
    Serial.println(farm_.intakeClimate.temperature, 2);
    Serial.print(F("intake.humidity_pct="));
    Serial.println(farm_.intakeClimate.humidity, 2);
    Serial.print(F("intake.last_read_ms="));
    Serial.println(farm_.intakeClimate.lastReadAt);
    Serial.print(F("intake.last_ok_ms="));
    Serial.println(farm_.intakeClimate.lastSuccessfulReadAt);

    Serial.print(F("plant.valid="));
    Serial.println(farm_.plantClimate.isValid ? 1 : 0);
    Serial.print(F("plant.temp_c="));
    Serial.println(farm_.plantClimate.temperature, 2);
    Serial.print(F("plant.humidity_pct="));
    Serial.println(farm_.plantClimate.humidity, 2);
    Serial.print(F("plant.last_read_ms="));
    Serial.println(farm_.plantClimate.lastReadAt);
    Serial.print(F("plant.last_ok_ms="));
    Serial.println(farm_.plantClimate.lastSuccessfulReadAt);

    Serial.print(F("soil.valid="));
    Serial.println(farm_.soilMoisture.isValid ? 1 : 0);
    Serial.print(F("soil.raw="));
    Serial.println(farm_.soilMoisture.raw);
    Serial.print(F("soil.moisture_pct="));
    Serial.println(farm_.soilMoisture.moisturePercent, 2);
    Serial.print(F("soil.last_read_ms="));
    Serial.println(farm_.soilMoisture.lastReadAt);
    Serial.print(F("soil.last_ok_ms="));
    Serial.println(farm_.soilMoisture.lastSuccessfulReadAt);
}

void SerialCommandController::printReadActuators_() const {
    Serial.println(F("DATA ACTUATORS"));

    Serial.print(F("testing.mode="));
    Serial.println(farm_.testingControl.modeEnabled ? 1 : 0);

    Serial.print(F("relay.target.pump="));
    Serial.println(farm_.relays.pumpEnabled ? 1 : 0);
    Serial.print(F("relay.target.humidifier="));
    Serial.println(farm_.relays.humidifierEnabled ? 1 : 0);
    Serial.print(F("relay.target.lamp="));
    Serial.println(farm_.relays.lampEnabled ? 1 : 0);

    RelayState activeRelays = farm_.testingControl.modeEnabled ? farm_.testingControl.relays : farm_.relays;
    if (!farm_.testingControl.modeEnabled) {
        const bool hasBlockingHumidifierError =
            isErrorPresent(farm_.errorLog, ErrorCode::DhtIntakeReadFailed) ||
            isErrorPresent(farm_.errorLog, ErrorCode::DhtPlantReadFailed) ||
            isErrorPresent(farm_.errorLog, ErrorCode::DhtIntakeImplausible) ||
            isErrorPresent(farm_.errorLog, ErrorCode::DhtPlantImplausible) ||
            isErrorPresent(farm_.errorLog, ErrorCode::HumidifierUnderperformance);
        if (!farm_.climateTargets.humidityControlEnabled || hasBlockingHumidifierError) {
            activeRelays.humidifierEnabled = false;
        }
    }
    Serial.print(F("relay.active.pump="));
    Serial.println(activeRelays.pumpEnabled ? 1 : 0);
    Serial.print(F("relay.active.humidifier="));
    Serial.println(activeRelays.humidifierEnabled ? 1 : 0);
    Serial.print(F("relay.active.lamp="));
    Serial.println(activeRelays.lampEnabled ? 1 : 0);

    Serial.print(F("fan.target.intake_duty="));
    Serial.println(farm_.fanStatus.intakeDuty);
    Serial.print(F("fan.target.exhaust_duty="));
    Serial.println(farm_.fanStatus.exhaustDuty);

    const uint8_t activeIntakeDuty = farm_.testingControl.modeEnabled ? farm_.testingControl.intakeDuty : farm_.fanStatus.intakeDuty;
    const uint8_t activeExhaustDuty = farm_.testingControl.modeEnabled ? farm_.testingControl.exhaustDuty : farm_.fanStatus.exhaustDuty;
    Serial.print(F("fan.active.intake_duty="));
    Serial.println(activeIntakeDuty);
    Serial.print(F("fan.active.exhaust_duty="));
    Serial.println(activeExhaustDuty);

    Serial.print(F("fan.rpm.intake="));
    Serial.println(farm_.fanStatus.intakeRpm);
    Serial.print(F("fan.rpm.exhaust="));
    Serial.println(farm_.fanStatus.exhaustRpm);
}

void SerialCommandController::printReadErrors_() const {
    Serial.println(F("DATA ERRORS"));
    Serial.print(F("errors.count="));
    Serial.println(farm_.errorLog.count);

    for (uint8_t index = 0; index < farm_.errorLog.count; index++) {
        const ErrorLogState::Entry& entry = farm_.errorLog.entries[index];
        char textBuffer[errorTextBufferSize]{};
        errorCodeToText(entry.code, textBuffer, sizeof(textBuffer));

        Serial.print(F("error["));
        Serial.print(index);
        Serial.print(F("].code="));
        Serial.println(static_cast<uint8_t>(entry.code));

        Serial.print(F("error["));
        Serial.print(index);
        Serial.print(F("].present="));
        Serial.println(entry.present ? 1 : 0);

        Serial.print(F("error["));
        Serial.print(index);
        Serial.print(F("].last_seen_ms="));
        Serial.println(entry.lastSeenAt);

        Serial.print(F("error["));
        Serial.print(index);
        Serial.print(F("].text="));
        Serial.println(textBuffer);
    }
}

void SerialCommandController::printUnknownCommand_() const {
    Serial.println(F("ERR unknown_command"));
    Serial.println(F("END"));
}

void SerialCommandController::processWriteSetting_() {
    if (writeSettingKey_[0] == '\0' || writeSettingValue_[0] == '\0') {
        Serial.println(F("ERR invalid_write_syntax"));
        Serial.println(F("END"));
        return;
    }

    if (!applySetting_(writeSettingKey_, writeSettingValue_)) {
        Serial.println(F("ERR invalid_setting_or_value"));
        Serial.println(F("END"));
        return;
    }

    Serial.println(F("OK WRITE SETTINGS"));
    Serial.println(F("END"));
}

void SerialCommandController::processWriteErrors_() {
    if (equalsIgnoreCase_(writeErrorAction_, "CLEAR_ALL")) {
        clearAllErrors(farm_.errorLog);
        Serial.println(F("OK WRITE ERRORS CLEAR_ALL"));
        Serial.println(F("END"));
        return;
    }

    if (equalsIgnoreCase_(writeErrorAction_, "CLEAR_PRESENT")) {
        for (uint8_t i = 0; i < farm_.errorLog.count; ++i) {
            farm_.errorLog.entries[i].present = false;
        }
        Serial.println(F("OK WRITE ERRORS CLEAR_PRESENT"));
        Serial.println(F("END"));
        return;
    }

    if (equalsIgnoreCase_(writeErrorAction_, "CLEAR_CODE")) {
        ErrorCode code = ErrorCode::None;
        if (!parseErrorCode_(writeSettingValue_, code) || !isValidErrorCode_(code)) {
            Serial.println(F("ERR invalid_error_code"));
            Serial.println(F("END"));
            return;
        }

        if (!setErrorPresentByCode(farm_.errorLog, code, false)) {
            Serial.println(F("ERR error_code_not_found"));
            Serial.println(F("END"));
            return;
        }

        Serial.println(F("OK WRITE ERRORS CLEAR_CODE"));
        Serial.println(F("END"));
        return;
    }

    Serial.println(F("ERR unknown_error_action"));
    Serial.println(F("END"));
}

bool SerialCommandController::applySetting_(const char* key, const char* value) {
    uint16_t u16Buffer = 0;
    uint8_t u8Buffer = 0;
    bool flag = false;

    if (equalsIgnoreCase_(key, "light.start_min")) {
        if (!parseUint16_(value, u16Buffer) || u16Buffer > maxMinuteOfDay) {
            return false;
        }
        farm_.lightSchedule.startMinuteOfDay = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase_(key, "light.end_min")) {
        if (!parseUint16_(value, u16Buffer) || u16Buffer > maxMinuteOfDay) {
            return false;
        }
        farm_.lightSchedule.endMinuteOfDay = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase_(key, "humidity.ctrl")) {
        if (!parseBool_(value, flag)) {
            return false;
        }
        farm_.climateTargets.humidityControlEnabled = flag;
        return true;
    }

    if (equalsIgnoreCase_(key, "humidity.min")) {
        if (!parseUint8_(value, u8Buffer) || u8Buffer > maxPercent) {
            return false;
        }
        farm_.climateTargets.humidityMinPercent = u8Buffer;
        if (farm_.climateTargets.humidityMaxPercent < u8Buffer) {
            farm_.climateTargets.humidityMaxPercent = u8Buffer;
        }
        return true;
    }

    if (equalsIgnoreCase_(key, "humidity.max")) {
        if (!parseUint8_(value, u8Buffer) || u8Buffer > maxPercent) {
            return false;
        }
        farm_.climateTargets.humidityMaxPercent = u8Buffer;
        if (farm_.climateTargets.humidityMinPercent > u8Buffer) {
            farm_.climateTargets.humidityMinPercent = u8Buffer;
        }
        return true;
    }

    if (equalsIgnoreCase_(key, "temperature.ctrl")) {
        if (!parseBool_(value, flag)) {
            return false;
        }
        farm_.climateTargets.temperatureControlEnabled = flag;
        return true;
    }

    if (equalsIgnoreCase_(key, "temperature.min_c")) {
        if (!parseUint8_(value, u8Buffer) || u8Buffer > maxTemperature) {
            return false;
        }
        farm_.climateTargets.temperatureMinC = u8Buffer;
        if (farm_.climateTargets.temperatureMaxC < u8Buffer) {
            farm_.climateTargets.temperatureMaxC = u8Buffer;
        }
        return true;
    }

    if (equalsIgnoreCase_(key, "temperature.max_c")) {
        if (!parseUint8_(value, u8Buffer) || u8Buffer > maxTemperature) {
            return false;
        }
        farm_.climateTargets.temperatureMaxC = u8Buffer;
        if (farm_.climateTargets.temperatureMinC > u8Buffer) {
            farm_.climateTargets.temperatureMinC = u8Buffer;
        }
        return true;
    }

    if (equalsIgnoreCase_(key, "watering.enabled")) {
        if (!parseBool_(value, flag)) {
            return false;
        }
        farm_.watering.enabled = flag;
        return true;
    }

    if (equalsIgnoreCase_(key, "watering.interval_min")) {
        if (!parseUint16_(value, u16Buffer) || u16Buffer > maxWateringIntervalMinutes) {
            return false;
        }
        farm_.watering.intervalMinutes = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase_(key, "watering.duration_s")) {
        if (!parseUint16_(value, u16Buffer) || u16Buffer > maxWateringDurationSeconds) {
            return false;
        }
        farm_.watering.durationSeconds = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase_(key, "soil.interval_s")) {
        if (!parseUint16_(value, u16Buffer)) {
            return false;
        }
        farm_.soilMoistureSettings.pollIntervalSeconds = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase_(key, "soil.threshold_raw")) {
        if (!parseUint16_(value, u16Buffer) || u16Buffer > maxSoilMoistureRaw) {
            return false;
        }
        farm_.soilMoistureSettings.dryThresholdRaw = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase_(key, "soil.delay_s")) {
        if (!parseUint16_(value, u16Buffer)) {
            return false;
        }
        farm_.soilMoistureSettings.dryTriggerDelaySeconds = u16Buffer;
        return true;
    }

    if (equalsIgnoreCase_(key, "manual_fan.intake_duty")) {
        if (!parseUint8_(value, u8Buffer) || u8Buffer > maxPercent) {
            return false;
        }
        farm_.manualFan.intakeDuty = u8Buffer;
        return true;
    }

    if (equalsIgnoreCase_(key, "manual_fan.exhaust_duty")) {
        if (!parseUint8_(value, u8Buffer) || u8Buffer > maxPercent) {
            return false;
        }
        farm_.manualFan.exhaustDuty = u8Buffer;
        return true;
    }

    return false;
}

bool SerialCommandController::parseBool_(const char* text, bool& outValue) {
    if (equalsIgnoreCase_(text, "1") || equalsIgnoreCase_(text, "true") || equalsIgnoreCase_(text, "on")) {
        outValue = true;
        return true;
    }

    if (equalsIgnoreCase_(text, "0") || equalsIgnoreCase_(text, "false") || equalsIgnoreCase_(text, "off")) {
        outValue = false;
        return true;
    }

    return false;
}

bool SerialCommandController::parseUint16_(const char* text, uint16_t& outValue) {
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

bool SerialCommandController::parseUint8_(const char* text, uint8_t& outValue) {
    uint16_t value = 0;
    if (!parseUint16_(text, value) || value > maxUint8) {
        return false;
    }

    outValue = static_cast<uint8_t>(value);
    return true;
}

bool SerialCommandController::parseErrorCode_(const char* text, ErrorCode& outCode) {
    uint8_t numericCode = 0;
    if (!parseUint8_(text, numericCode)) {
        return false;
    }

    outCode = static_cast<ErrorCode>(numericCode);
    return true;
}

bool SerialCommandController::isValidErrorCode_(const ErrorCode code) {
    switch (code) {
        case ErrorCode::DhtIntakeReadFailed:
        case ErrorCode::DhtPlantReadFailed:
        case ErrorCode::DhtIntakeImplausible:
        case ErrorCode::DhtPlantImplausible:
        case ErrorCode::HumidifierUnderperformance:
        case ErrorCode::TemperatureLowOutOfRangePersistent:
        case ErrorCode::TemperatureHighOutOfRangePersistent:
        case ErrorCode::FanIntakeCannotStop:
        case ErrorCode::FanExhaustCannotStop:
            return true;
        case ErrorCode::None:
        default:
            return false;
    }
}

bool SerialCommandController::equalsIgnoreCase_(const char* left, const char* right) {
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
