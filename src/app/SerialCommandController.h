#ifndef THEMOONFARM_SERIALCOMMANDCONTROLLER_H
#define THEMOONFARM_SERIALCOMMANDCONTROLLER_H

#include <Arduino.h>

#include "app/AppState.h"

class SerialCommandController {
public:
    explicit SerialCommandController(FarmState& farmState);

    void init();
    void tick();

private:
    static constexpr uint8_t tokenBufferSize_ = 24;

    enum class ParseStage : uint8_t {
        Command = 0,
        ReadScope = 1,
        WriteScope = 2,
        WriteSettingKey = 3,
        WriteSettingValue = 4,
        WriteErrorAction = 5,
        WriteErrorCode = 6,
        Done = 7,
    };

    enum class CommandKind : uint8_t {
        Unknown = 0,
        Read = 1,
        Write = 2,
    };

    enum class WriteScope : uint8_t {
        Unknown = 0,
        Settings = 1,
        Errors = 2,
    };

    void consumeChar_(char inputChar);
    void handleToken_();
    bool handleCommandToken_();
    bool handleReadScopeToken_();
    bool handleWriteScopeToken_();
    bool handleWriteSettingKeyToken_();
    bool handleWriteSettingValueToken_();
    bool handleWriteErrorActionToken_();
    bool handleWriteErrorCodeToken_();
    void finalizeLine_();
    void resetParser_();
    void enterDiscardMode_();
    void processRead_(const char* scope);
    void processWriteSetting_();
    void processWriteErrors_();
    bool applySetting_(const char* key, const char* value);
    bool parseBool_(const char* text, bool& outValue);
    bool parseUint16_(const char* text, uint16_t& outValue);
    bool parseUint8_(const char* text, uint8_t& outValue);
    bool parseErrorCode_(const char* text, ErrorCode& outCode);
    bool isValidErrorCode_(ErrorCode code);
    void printHelp_() const;
    void printReadAll_() const;
    void printReadSettings_() const;
    void printReadSensors_() const;
    void printReadActuators_() const;
    void printReadErrors_() const;
    void printUnknownCommand_() const;

    static bool equalsIgnoreCase_(const char* left, const char* right);
    FarmState& farm_;
    char tokenBuffer_[tokenBufferSize_]{};
    uint8_t tokenLength_ = 0;
    bool hasToken_ = false;
    bool discardUntilEol_ = false;
    ParseStage parseStage_ = ParseStage::Command;
    CommandKind commandKind_ = CommandKind::Unknown;
    WriteScope writeScope_ = WriteScope::Unknown;
    bool commandHandled_ = false;
    char writeSettingKey_[tokenBufferSize_]{};
    char writeSettingValue_[tokenBufferSize_]{};
    char writeErrorAction_[tokenBufferSize_]{};
};

#endif //THEMOONFARM_SERIALCOMMANDCONTROLLER_H
