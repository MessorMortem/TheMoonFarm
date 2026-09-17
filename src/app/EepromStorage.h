#ifndef THEMOONFARM_EEPROMSTORAGE_H
#define THEMOONFARM_EEPROMSTORAGE_H

#include <Arduino.h>
#include <Preferences.h>

#include "app/AppState.h"

class EepromStorage {
public:
    explicit EepromStorage(FarmState& farmState)
        : farm_(farmState) {
    }

    void init();
    void sync();
    void flush();

private:
    struct PersistedErrorEntry {
        uint8_t code = 0;
        uint8_t present = 0;
        uint32_t lastSeenAt = 0;
    };

    struct PersistedErrorLog {
        uint8_t count = 0;
        PersistedErrorEntry entries[ErrorLogState::capacity]{};
    };

    struct PersistedSettings {
        LightSchedule lightSchedule{};
        ClimateTargets climateTargets{};
        WateringSettings watering{};
        SoilMoistureSettings soilMoistureSettings{};
        ManualFanSettings manualFan{};
    };

    struct PersistedPayload {
        PersistedSettings settings{};
        PersistedErrorLog errorLog{};
    };

    struct PersistedBlob {
        uint32_t magic = 0;
        uint16_t version = 0;
        PersistedPayload payload{};
        uint32_t checksum = 0;
    };

    static constexpr uint32_t magic_ = 0x4D464552UL; // "MFER"
    static constexpr uint16_t version_ = 2;
    static constexpr const char* storageNamespace_ = "moonfarm";
    static constexpr const char* blobKey_ = "settings";
    static constexpr unsigned long minWriteIntervalMs_ = 1000UL;
    static constexpr unsigned long debounceMs_ = 300UL;

    static uint32_t checksum_(const PersistedPayload& payload);
    static bool isValidBlob_(const PersistedBlob& blob);
    static PersistedPayload snapshotFromFarm_(const FarmState& farm);
    static void applyPayload_(FarmState& farm, const PersistedPayload& payload);

    void writeBlob_(const PersistedBlob& blob);
    PersistedBlob readBlob_();
    PersistedBlob buildBlobFromState_() const;

    FarmState& farm_;
    Preferences storage_;
    PersistedPayload lastSynced_{};
    bool hasLastSynced_ = false;
    bool pendingDirty_ = false;
    unsigned long firstDirtyAt_ = 0;
    unsigned long lastWriteAt_ = 0;
};

#endif //THEMOONFARM_EEPROMSTORAGE_H
