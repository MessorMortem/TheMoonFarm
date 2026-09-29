#ifndef THEMOONFARM_HISTORYSTORE_H
#define THEMOONFARM_HISTORYSTORE_H

#include <Arduino.h>
#include <esp_partition.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Fixed-size records for the on-device history log. Everything is a plain 24-byte packed struct so the
// log is a flat array in flash: no allocation, no parsing, and a record is either fully present (CRC
// matches) or ignored. Wire encoding for the network API lives in NetworkApiServer / docs/network-api.md.
namespace History {

constexpr size_t recordSize = 24;
constexpr uint32_t minValidUnixTime = 1577836800UL; // 2020-01-01; anything earlier means the clock isn't set

enum class RecordType : uint8_t {
    Sample = 1,
    Event = 2,
};

enum class EventKind : uint8_t {
    Boot = 1,            // data[0]=esp_reset_reason(), data[1..2]=present-error bitmask (bit = ErrorCode), LE
    ErrorRaised = 2,     // data[0]=ErrorCode
    ErrorCleared = 3,    // data[0]=ErrorCode
    TestingMode = 4,     // data[0]=0 off / 1 on
    WateringStarted = 5, // data[0]=WateringTrigger (1 schedule, 2 soil dry)
    WateringEnded = 6,
    TempRange = 7,       // data[0]=0 in range / 1 below min / 2 above max, data[1..2]=plant temp x10 (int16 LE)
    HumidityRange = 8,   // same layout, value is plant humidity x10 (int16 LE)
    Config = 9,          // data[0..6]=temp ctrl, temp min, temp max, hum ctrl, hum min, hum max, fan layout
};

// SampleRecord::flags bits.
namespace SampleFlag {
    constexpr uint16_t pumpActive = 1U << 0;
    constexpr uint16_t humidifierActive = 1U << 1;
    constexpr uint16_t lampActive = 1U << 2;
    constexpr uint16_t intakeValid = 1U << 3;
    constexpr uint16_t plantValid = 1U << 4;
    constexpr uint16_t soilValid = 1U << 5;
    constexpr uint16_t testingMode = 1U << 6;
    constexpr uint16_t tempLow = 1U << 7;
    constexpr uint16_t tempHigh = 1U << 8;
    constexpr uint16_t humidityLow = 1U << 9;
    constexpr uint16_t humidityHigh = 1U << 10;
    constexpr uint16_t tempControlEnabled = 1U << 11;
    constexpr uint16_t humidityControlEnabled = 1U << 12;
    constexpr uint16_t errorPresent = 1U << 13;
    constexpr uint16_t rangeMask = tempLow | tempHigh | humidityLow | humidityHigh;
}

struct __attribute__((packed)) SampleRecord {
    uint32_t ts;
    uint8_t type; // RecordType::Sample
    uint16_t flags;
    int16_t intakeTempX10;
    uint16_t intakeHumX10;
    int16_t plantTempX10;
    uint16_t plantHumX10;
    uint16_t soilRaw;
    uint8_t intakeDuty;  // duty actually applied (after testing-mode override)
    uint8_t exhaustDuty;
    uint16_t intakeRpm;
    uint16_t exhaustRpm;
    uint8_t crc;
};

struct __attribute__((packed)) EventRecord {
    uint32_t ts;
    uint8_t type; // RecordType::Event
    uint8_t kind; // EventKind
    uint8_t data[17];
    uint8_t crc;
};

union Record {
    uint8_t raw[recordSize];
    SampleRecord sample;
    EventRecord event;
};

static_assert(sizeof(SampleRecord) == recordSize, "SampleRecord must be exactly one slot");
static_assert(sizeof(EventRecord) == recordSize, "EventRecord must be exactly one slot");

inline uint32_t recordTimestamp(const Record& record) {
    uint32_t ts;
    memcpy(&ts, record.raw, sizeof(ts));
    return ts;
}

inline RecordType recordType(const Record& record) {
    return static_cast<RecordType>(record.raw[4]);
}

} // namespace History

// Flash-backed ring log on the dedicated `history` partition (partitions.csv). The partition is split
// into 4 KB sectors, each starting with a small header (sequence number + first timestamp) followed by
// 170 records. Records are appended in place (flash bits only go 1->0, so a blank slot is all 0xFF) and a
// sector is erased only when the ring advances into it, so wear is one erase per 170 records per sector -
// negligible next to what the partition can absorb. Nothing is buffered in RAM, so a power cut loses at
// most the record being written.
//
// Positions are exposed as opaque cursors (sector sequence << 8 | slot), monotonic in write order, that
// callers can hand back later to resume reading; a cursor pointing at overwritten data snaps forward to
// the oldest surviving record.
//
// Thread-safe: the main loop appends while the network task reads.
class HistoryStore {
public:
    static constexpr size_t sectorSize = 4096;
    static constexpr size_t sectorHeaderSize = 16;
    static constexpr uint16_t recordsPerSector = (sectorSize - sectorHeaderSize) / History::recordSize;

    struct Stats {
        uint32_t records = 0;
        uint32_t capacity = 0;
        uint32_t oldestTimestamp = 0;
        uint32_t nextCursor = 0;
    };

    // Returns false (and leaves the store disabled) if the history partition is missing.
    bool init();
    bool ready() const { return ready_; }

    bool append(History::Record& record);

    // Reads the record at `cursor` (0 = oldest) and advances `cursor` past it, skipping corrupt slots.
    // Returns false once there is nothing more to read right now; `cursor` is then the position the next
    // record will be written at, so polling with it later picks up exactly where this left off.
    // `recordCursor`, when given, receives the record's own position (`cursor` on entry may be 0 or stale).
    bool read(uint32_t& cursor, History::Record& out, uint32_t* recordCursor = nullptr);

    // Cursor of a sector guaranteed to start at or before `unixTime` (callers still filter by timestamp).
    uint32_t cursorSince(uint32_t unixTime);

    Stats stats();

private:
    struct SectorHeader {
        uint32_t magic;
        uint32_t seq;
        uint32_t firstTimestamp;
        uint32_t check;
    };

    static constexpr uint32_t sectorMagic_ = 0x48495354UL; // "HIST"

    class Lock {
    public:
        explicit Lock(SemaphoreHandle_t mutex) : mutex_(mutex) { xSemaphoreTake(mutex_, portMAX_DELAY); }
        ~Lock() { xSemaphoreGive(mutex_); }
    private:
        SemaphoreHandle_t mutex_;
    };

    static uint8_t crc8_(const uint8_t* data, size_t length);
    static uint32_t headerCheck_(const SectorHeader& header);
    static bool isBlank_(const History::Record& record);

    size_t sectorOffset_(uint32_t physicalSector) const { return static_cast<size_t>(physicalSector) * sectorSize; }
    uint32_t physicalForSeq_(uint32_t seq) const;
    bool readHeader_(uint32_t physicalSector, SectorHeader& header) const;
    bool readRecord_(uint32_t physicalSector, uint16_t slot, History::Record& record) const;
    bool advanceSector_(uint32_t firstTimestamp);
    uint32_t normalizedCursor_(uint32_t seq, uint16_t slot) const;

    const esp_partition_t* partition_ = nullptr;
    SemaphoreHandle_t mutex_ = nullptr;
    bool ready_ = false;
    uint32_t sectorCount_ = 0;
    uint32_t newestSeq_ = 0; // 0 = log is empty
    uint32_t oldestSeq_ = 0;
    uint32_t newestPhysical_ = 0;
    uint16_t writeSlot_ = 0;
};

#endif //THEMOONFARM_HISTORYSTORE_H
