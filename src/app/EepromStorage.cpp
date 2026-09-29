#include "app/EepromStorage.h"

#include <string.h>

void EepromStorage::init() {
    storage_.begin(storageNamespace_, false);

    const PersistedBlob blob = readBlob_();
    if (isValidBlob_(blob)) {
        applyPayload_(farm_, blob.payload);
        lastSynced_ = blob.payload;
        hasLastSynced_ = true;
        lastWriteAt_ = millis();
        return;
    }

    // Older firmware's blob is carried over when it is recognizable, otherwise defaults are written.
    migrateFromV2_();
    flush();
}

void EepromStorage::sync() {
    const unsigned long now = millis();
    const PersistedPayload current = snapshotFromFarm_(farm_);
    if (hasLastSynced_ && memcmp(&current, &lastSynced_, sizeof(PersistedPayload)) == 0) {
        pendingDirty_ = false;
        return;
    }

    if (!pendingDirty_) {
        pendingDirty_ = true;
        firstDirtyAt_ = now;
        return;
    }

    if (now - firstDirtyAt_ < debounceMs_) {
        return;
    }

    if (now - lastWriteAt_ < minWriteIntervalMs_) {
        return;
    }

    const PersistedBlob blob = buildBlobFromState_();
    writeBlob_(blob);
    lastSynced_ = blob.payload;
    hasLastSynced_ = true;
    pendingDirty_ = false;
    lastWriteAt_ = now;
}

void EepromStorage::flush() {
    const unsigned long now = millis();
    const PersistedBlob blob = buildBlobFromState_();
    writeBlob_(blob);
    lastSynced_ = blob.payload;
    hasLastSynced_ = true;
    pendingDirty_ = false;
    firstDirtyAt_ = 0;
    lastWriteAt_ = now;
}

uint32_t EepromStorage::checksumBytes_(const void* data, const size_t size) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    uint32_t hash = 2166136261UL;
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 16777619UL;
    }
    return hash;
}

uint32_t EepromStorage::checksum_(const PersistedPayload& payload) {
    return checksumBytes_(&payload, sizeof(PersistedPayload));
}

bool EepromStorage::migrateFromV2_() {
    if (storage_.getBytesLength(blobKey_) != sizeof(LegacyV2Blob)) {
        return false;
    }

    LegacyV2Blob legacy{};
    storage_.getBytes(blobKey_, &legacy, sizeof(legacy));
    if (legacy.magic != magic_ || legacy.version != 2 ||
        legacy.checksum != checksumBytes_(&legacy.payload, sizeof(legacy.payload))) {
        return false;
    }

    farm_.lightSchedule = legacy.payload.settings.lightSchedule;
    farm_.climateTargets = legacy.payload.settings.climateTargets;
    farm_.watering = legacy.payload.settings.watering;
    farm_.soilMoistureSettings = legacy.payload.settings.soilMoistureSettings;
    farm_.manualFan = legacy.payload.settings.manualFan;

    const uint8_t count =
        legacy.payload.errorLog.count > legacyV2ErrorCapacity_ ? legacyV2ErrorCapacity_ : legacy.payload.errorLog.count;
    farm_.errorLog.count = count;
    for (uint8_t i = 0; i < count; ++i) {
        farm_.errorLog.entries[i].code = static_cast<ErrorCode>(legacy.payload.errorLog.entries[i].code);
        farm_.errorLog.entries[i].present = legacy.payload.errorLog.entries[i].present != 0;
        farm_.errorLog.entries[i].lastSeenAt = legacy.payload.errorLog.entries[i].lastSeenAt;
    }

    Serial.println(F("SETTINGS MIGRATED FROM V2"));
    return true;
}

bool EepromStorage::isValidBlob_(const PersistedBlob& blob) {
    if (blob.magic != magic_ || blob.version != version_) {
        return false;
    }

    return blob.checksum == checksum_(blob.payload);
}

EepromStorage::PersistedPayload EepromStorage::snapshotFromFarm_(const FarmState& farm) {
    PersistedPayload payload{};
    payload.settings.lightSchedule = farm.lightSchedule;
    payload.settings.climateTargets = farm.climateTargets;
    payload.settings.watering = farm.watering;
    payload.settings.soilMoistureSettings = farm.soilMoistureSettings;
    payload.settings.manualFan = farm.manualFan;
    payload.settings.fanControl = farm.fanControl;

    payload.errorLog.count = farm.errorLog.count;
    for (uint8_t i = 0; i < ErrorLogState::capacity; ++i) {
        payload.errorLog.entries[i].code = static_cast<uint8_t>(farm.errorLog.entries[i].code);
        payload.errorLog.entries[i].present = farm.errorLog.entries[i].present ? 1U : 0U;
        payload.errorLog.entries[i].lastSeenAt = farm.errorLog.entries[i].lastSeenAt;
    }

    return payload;
}

void EepromStorage::applyPayload_(FarmState& farm, const PersistedPayload& payload) {
    farm.lightSchedule = payload.settings.lightSchedule;
    farm.climateTargets = payload.settings.climateTargets;
    farm.watering = payload.settings.watering;
    farm.soilMoistureSettings = payload.settings.soilMoistureSettings;
    farm.manualFan = payload.settings.manualFan;
    farm.fanControl = payload.settings.fanControl;
    if (static_cast<uint8_t>(farm.fanControl.climateFans) > static_cast<uint8_t>(FanClimateLayout::ExhaustOnly)) {
        farm.fanControl.climateFans = FanClimateLayout::Both;
    }

    farm.errorLog.count = payload.errorLog.count > ErrorLogState::capacity ? ErrorLogState::capacity : payload.errorLog.count;
    for (uint8_t i = 0; i < ErrorLogState::capacity; ++i) {
        farm.errorLog.entries[i].code = static_cast<ErrorCode>(payload.errorLog.entries[i].code);
        farm.errorLog.entries[i].present = payload.errorLog.entries[i].present != 0;
        farm.errorLog.entries[i].lastSeenAt = payload.errorLog.entries[i].lastSeenAt;
    }
}

void EepromStorage::writeBlob_(const PersistedBlob& blob) {
    storage_.putBytes(blobKey_, &blob, sizeof(blob));
}

EepromStorage::PersistedBlob EepromStorage::readBlob_() {
    PersistedBlob blob{};
    if (storage_.getBytesLength(blobKey_) != sizeof(blob)) {
        return blob;
    }

    storage_.getBytes(blobKey_, &blob, sizeof(blob));
    return blob;
}

EepromStorage::PersistedBlob EepromStorage::buildBlobFromState_() const {
    PersistedBlob blob{};
    blob.magic = magic_;
    blob.version = version_;
    blob.payload = snapshotFromFarm_(farm_);
    blob.checksum = checksum_(blob.payload);
    return blob;
}
