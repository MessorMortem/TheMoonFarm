#include "app/HistoryStore.h"

#include <string.h>

namespace {
constexpr esp_partition_subtype_t historySubtype = static_cast<esp_partition_subtype_t>(0x40);
constexpr const char* historyPartitionLabel = "history";
}

uint8_t HistoryStore::crc8_(const uint8_t* data, const size_t length) {
    uint8_t crc = 0;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x80U) ? static_cast<uint8_t>((crc << 1) ^ 0x07U) : static_cast<uint8_t>(crc << 1);
        }
    }
    return crc;
}

uint32_t HistoryStore::headerCheck_(const SectorHeader& header) {
    return header.magic ^ header.seq ^ header.firstTimestamp ^ 0xA5A5A5A5UL;
}

bool HistoryStore::isBlank_(const History::Record& record) {
    for (size_t i = 0; i < History::recordSize; ++i) {
        if (record.raw[i] != 0xFF) {
            return false;
        }
    }
    return true;
}

bool HistoryStore::init() {
    partition_ = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, historySubtype, historyPartitionLabel);
    if (partition_ == nullptr) {
        Serial.println(F("HISTORY PARTITION NOT FOUND - HISTORY DISABLED"));
        return false;
    }

    mutex_ = xSemaphoreCreateMutex();
    sectorCount_ = partition_->size / sectorSize;
    if (mutex_ == nullptr || sectorCount_ < 2) {
        return false;
    }

    // Newest sector = highest valid sequence; oldest = lowest. Sectors with an invalid header (never
    // used, or interrupted mid-erase) are simply not part of the ring yet.
    uint32_t minSeq = 0;
    for (uint32_t physical = 0; physical < sectorCount_; ++physical) {
        SectorHeader header;
        if (!readHeader_(physical, header)) {
            continue;
        }
        if (newestSeq_ == 0 || header.seq > newestSeq_) {
            newestSeq_ = header.seq;
            newestPhysical_ = physical;
        }
        if (minSeq == 0 || header.seq < minSeq) {
            minSeq = header.seq;
        }
    }
    oldestSeq_ = minSeq;

    if (newestSeq_ == 0) {
        newestPhysical_ = sectorCount_ - 1; // so the first advance lands on sector 0
        writeSlot_ = 0;
    } else {
        // Next free slot = one past the last non-blank one (a torn write leaves a non-blank, CRC-bad slot
        // that must be skipped, not overwritten - flash can't be rewritten without an erase).
        writeSlot_ = 0;
        History::Record record;
        for (uint16_t slot = 0; slot < recordsPerSector; ++slot) {
            if (readRecord_(newestPhysical_, slot, record) && !isBlank_(record)) {
                writeSlot_ = slot + 1;
            }
        }
    }

    ready_ = true;
    Serial.printf(
        "HISTORY READY sectors=%u newest_seq=%u slot=%u\n",
        static_cast<unsigned>(sectorCount_),
        static_cast<unsigned>(newestSeq_),
        static_cast<unsigned>(writeSlot_));
    return true;
}

bool HistoryStore::readHeader_(const uint32_t physicalSector, SectorHeader& header) const {
    if (esp_partition_read(partition_, sectorOffset_(physicalSector), &header, sizeof(header)) != ESP_OK) {
        return false;
    }
    return header.magic == sectorMagic_ && header.check == headerCheck_(header) && header.seq != 0;
}

bool HistoryStore::readRecord_(const uint32_t physicalSector, const uint16_t slot, History::Record& record) const {
    const size_t offset = sectorOffset_(physicalSector) + sectorHeaderSize + static_cast<size_t>(slot) * History::recordSize;
    return esp_partition_read(partition_, offset, record.raw, History::recordSize) == ESP_OK;
}

uint32_t HistoryStore::physicalForSeq_(const uint32_t seq) const {
    const uint32_t back = (newestSeq_ - seq) % sectorCount_;
    return (newestPhysical_ + sectorCount_ - back) % sectorCount_;
}

bool HistoryStore::advanceSector_(const uint32_t firstTimestamp) {
    const uint32_t nextPhysical = (newestPhysical_ + 1) % sectorCount_;
    if (esp_partition_erase_range(partition_, sectorOffset_(nextPhysical), sectorSize) != ESP_OK) {
        return false;
    }

    SectorHeader header;
    header.magic = sectorMagic_;
    header.seq = newestSeq_ + 1;
    header.firstTimestamp = firstTimestamp;
    header.check = headerCheck_(header);
    if (esp_partition_write(partition_, sectorOffset_(nextPhysical), &header, sizeof(header)) != ESP_OK) {
        return false;
    }

    newestSeq_ = header.seq;
    newestPhysical_ = nextPhysical;
    writeSlot_ = 0;
    if (oldestSeq_ == 0) {
        oldestSeq_ = newestSeq_;
    }
    if (newestSeq_ - oldestSeq_ >= sectorCount_) {
        oldestSeq_ = newestSeq_ - sectorCount_ + 1;
    }
    return true;
}

bool HistoryStore::append(History::Record& record) {
    if (!ready_) {
        return false;
    }

    record.raw[History::recordSize - 1] = crc8_(record.raw, History::recordSize - 1);

    Lock lock(mutex_);
    if (newestSeq_ == 0 || writeSlot_ >= recordsPerSector) {
        if (!advanceSector_(History::recordTimestamp(record))) {
            return false;
        }
    }

    const size_t offset =
        sectorOffset_(newestPhysical_) + sectorHeaderSize + static_cast<size_t>(writeSlot_) * History::recordSize;
    // Consume the slot even if the write fails: a failed write may still have cleared some bits.
    writeSlot_++;
    return esp_partition_write(partition_, offset, record.raw, History::recordSize) == ESP_OK;
}

uint32_t HistoryStore::normalizedCursor_(const uint32_t seq, const uint16_t slot) const {
    return slot >= recordsPerSector ? (seq + 1) << 8 : (seq << 8) | slot;
}

bool HistoryStore::read(uint32_t& cursor, History::Record& out, uint32_t* recordCursor) {
    if (!ready_) {
        return false;
    }

    Lock lock(mutex_);
    if (newestSeq_ == 0) {
        cursor = 1UL << 8;
        return false;
    }

    uint32_t seq = cursor >> 8;
    uint16_t slot = static_cast<uint16_t>(cursor & 0xFFU);
    if (seq < oldestSeq_) {
        seq = oldestSeq_;
        slot = 0;
    }

    uint32_t headerVerifiedSeq = 0;
    while (seq <= newestSeq_) {
        const uint16_t slotsInSector = seq == newestSeq_ ? writeSlot_ : recordsPerSector;
        if (slot >= slotsInSector) {
            if (seq == newestSeq_) {
                break;
            }
            seq++;
            slot = 0;
            continue;
        }

        const uint32_t physical = physicalForSeq_(seq);
        if (headerVerifiedSeq != seq) {
            SectorHeader header;
            if (!readHeader_(physical, header) || header.seq != seq) {
                seq++;
                slot = 0;
                continue;
            }
            headerVerifiedSeq = seq;
        }

        History::Record record;
        const bool ok = readRecord_(physical, slot, record) && !isBlank_(record) &&
                        crc8_(record.raw, History::recordSize - 1) == record.raw[History::recordSize - 1];
        const uint16_t recordSlot = slot++;
        if (ok) {
            out = record;
            if (recordCursor != nullptr) {
                *recordCursor = (seq << 8) | recordSlot;
            }
            cursor = normalizedCursor_(seq, slot);
            return true;
        }
    }

    cursor = normalizedCursor_(seq, slot);
    return false;
}

uint32_t HistoryStore::cursorSince(const uint32_t unixTime) {
    if (!ready_) {
        return 0;
    }

    Lock lock(mutex_);
    if (newestSeq_ == 0) {
        return 0;
    }

    for (uint32_t seq = newestSeq_; seq >= oldestSeq_; --seq) {
        SectorHeader header;
        if (readHeader_(physicalForSeq_(seq), header) && header.seq == seq && header.firstTimestamp <= unixTime) {
            return seq << 8;
        }
        if (seq == oldestSeq_) {
            break;
        }
    }
    return oldestSeq_ << 8;
}

HistoryStore::Stats HistoryStore::stats() {
    Stats result;
    if (!ready_) {
        return result;
    }

    Lock lock(mutex_);
    result.capacity = sectorCount_ * recordsPerSector;
    if (newestSeq_ == 0) {
        result.nextCursor = 1UL << 8;
        return result;
    }

    result.records = (newestSeq_ - oldestSeq_) * recordsPerSector + writeSlot_;
    result.nextCursor = normalizedCursor_(newestSeq_, writeSlot_);

    SectorHeader header;
    if (readHeader_(physicalForSeq_(oldestSeq_), header)) {
        result.oldestTimestamp = header.firstTimestamp;
    }
    return result;
}
