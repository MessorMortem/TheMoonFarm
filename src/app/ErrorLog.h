#ifndef THEMOONFARM_ERRORLOG_H
#define THEMOONFARM_ERRORLOG_H

#include "app/AppState.h"

inline bool isErrorIndexValid(const ErrorLogState& log, const uint8_t index) {
    return index < log.count;
}

inline int8_t findErrorEntryIndex(const ErrorLogState& log, const ErrorCode code) {
    for (uint8_t i = 0; i < log.count; ++i) {
        if (log.entries[i].code == code) {
            return static_cast<int8_t>(i);
        }
    }
    return -1;
}

inline bool hasErrorCode(const ErrorLogState& log, const ErrorCode code) {
    return findErrorEntryIndex(log, code) >= 0;
}

inline bool isErrorPresent(const ErrorLogState& log, const ErrorCode code) {
    const int8_t idx = findErrorEntryIndex(log, code);
    return idx >= 0 && log.entries[static_cast<uint8_t>(idx)].present;
}

inline const ErrorLogState::Entry* getErrorByIndex(const ErrorLogState& log, const uint8_t index) {
    return isErrorIndexValid(log, index) ? &log.entries[index] : nullptr;
}

inline ErrorLogState::Entry* getErrorByIndex(ErrorLogState& log, const uint8_t index) {
    return isErrorIndexValid(log, index) ? &log.entries[index] : nullptr;
}

inline const ErrorLogState::Entry* getErrorByCode(const ErrorLogState& log, const ErrorCode code) {
    const int8_t idx = findErrorEntryIndex(log, code);
    return idx >= 0 ? &log.entries[static_cast<uint8_t>(idx)] : nullptr;
}

inline ErrorLogState::Entry* getErrorByCode(ErrorLogState& log, const ErrorCode code) {
    const int8_t idx = findErrorEntryIndex(log, code);
    return idx >= 0 ? &log.entries[static_cast<uint8_t>(idx)] : nullptr;
}

inline uint8_t findOldestErrorIndex(const ErrorLogState& log) {
    uint8_t oldestIndex = 0;
    for (uint8_t i = 1; i < log.count; ++i) {
        if (log.entries[i].lastSeenAt < log.entries[oldestIndex].lastSeenAt) {
            oldestIndex = i;
        }
    }
    return oldestIndex;
}

inline int8_t addError(ErrorLogState& log, const ErrorCode code, const bool present, const uint32_t lastSeenAt) {
    if (code == ErrorCode::None) {
        return -1;
    }

    const int8_t existing = findErrorEntryIndex(log, code);
    if (existing >= 0) {
        ErrorLogState::Entry& entry = log.entries[static_cast<uint8_t>(existing)];
        entry.present = present;
        return existing;
    }

    if (log.count < ErrorLogState::capacity) {
        const uint8_t index = log.count++;
        ErrorLogState::Entry& entry = log.entries[index];
        entry.code = code;
        entry.present = present;
        entry.lastSeenAt = lastSeenAt;
        return static_cast<int8_t>(index);
    }

    const uint8_t replaceIndex = findOldestErrorIndex(log);
    ErrorLogState::Entry& entry = log.entries[replaceIndex];
    entry.code = code;
    entry.present = present;
    entry.lastSeenAt = lastSeenAt;
    return static_cast<int8_t>(replaceIndex);
}

inline bool updateErrorByIndex(
    ErrorLogState& log,
    const uint8_t index,
    const bool present
) {
    ErrorLogState::Entry* entry = getErrorByIndex(log, index);
    if (entry == nullptr) {
        return false;
    }

    entry->present = present;
    return true;
}

inline bool updateErrorByCode(
    ErrorLogState& log,
    const ErrorCode code,
    const bool present
) {
    ErrorLogState::Entry* entry = getErrorByCode(log, code);
    if (entry == nullptr) {
        return false;
    }

    entry->present = present;
    return true;
}

inline bool setErrorPresentByIndex(ErrorLogState& log, const uint8_t index, const bool present) {
    ErrorLogState::Entry* entry = getErrorByIndex(log, index);
    if (entry == nullptr) {
        return false;
    }
    entry->present = present;
    return true;
}

inline bool setErrorPresentByCode(ErrorLogState& log, const ErrorCode code, const bool present) {
    ErrorLogState::Entry* entry = getErrorByCode(log, code);
    if (entry == nullptr) {
        return false;
    }
    entry->present = present;
    return true;
}

inline bool setErrorLastSeenByIndex(ErrorLogState& log, const uint8_t index, const uint32_t lastSeenAt) {
    ErrorLogState::Entry* entry = getErrorByIndex(log, index);
    if (entry == nullptr) {
        return false;
    }
    entry->lastSeenAt = lastSeenAt;
    return true;
}

inline bool setErrorLastSeenByCode(ErrorLogState& log, const ErrorCode code, const uint32_t lastSeenAt) {
    ErrorLogState::Entry* entry = getErrorByCode(log, code);
    if (entry == nullptr) {
        return false;
    }
    entry->lastSeenAt = lastSeenAt;
    return true;
}

inline int8_t upsertError(
    ErrorLogState& log,
    const ErrorCode code,
    const bool present,
    const uint32_t lastSeenAt
) {
    const int8_t existing = findErrorEntryIndex(log, code);
    if (existing >= 0) {
        updateErrorByIndex(log, static_cast<uint8_t>(existing), present);
        return existing;
    }
    return addError(log, code, present, lastSeenAt);
}

inline int8_t raiseError(ErrorLogState& log, const ErrorCode code, const uint32_t seenAt) {
    return upsertError(log, code, true, seenAt);
}

inline void clearErrorPresentFlag(ErrorLogState& log, const ErrorCode code) {
    setErrorPresentByCode(log, code, false);
}

inline void clearAllErrors(ErrorLogState& log) {
    log.count = 0;
    for (uint8_t i = 0; i < ErrorLogState::capacity; ++i) {
        log.entries[i] = ErrorLogState::Entry{};
    }
}

inline bool hasBlockingHumidifierError(const ErrorLogState& log) {
    return isErrorPresent(log, ErrorCode::DhtIntakeReadFailed) ||
           isErrorPresent(log, ErrorCode::DhtPlantReadFailed) ||
           isErrorPresent(log, ErrorCode::DhtIntakeImplausible) ||
           isErrorPresent(log, ErrorCode::DhtPlantImplausible) ||
           isErrorPresent(log, ErrorCode::HumidifierUnderperformance);
}

#endif //THEMOONFARM_ERRORLOG_H
