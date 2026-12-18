#include "storage.h"
#include "flash_raw.h"
#include "daisy_seed.h"
#include <cstddef>
#include <cstring>

// The host test (tools/storage_test.cpp) maps the flash onto a buffer.
#ifdef T3K_HOST_TEST
const uint8_t* SimMapped(uint32_t addr);
#define Mapped(addr) SimMapped(addr)
#else
#define Mapped(addr) reinterpret_cast<const uint8_t*>(addr)
#endif

namespace t3k_pedal {
namespace storage {
namespace {

constexpr uint32_t kMagic          = 0x50334B54; // "TK3P"
constexpr uint16_t kVersion        = 2;

// Version 1: the same record without model_key.
constexpr uint16_t kVersion1     = 1;
constexpr uint32_t kSizeV1       = offsetof(Record, model_key) + sizeof(uint32_t);
constexpr uint32_t kCrcOffsetV1  = offsetof(Record, model_key);
constexpr uint32_t kSlots          = kSize / kSlotSize;
constexpr uint32_t kSlotsPerSector = flash_raw::kSectorSize / kSlotSize;

static_assert(kBase % flash_raw::kSectorSize == 0, "log must start on a sector");
static_assert(kSize % flash_raw::kSectorSize == 0, "log must be whole sectors");

uint32_t next_slot = 0; // where the next save goes
uint32_t last_seq  = 0;
uint32_t save_ms   = 0;

// The data to program must be in RAM (flash_raw.h).
alignas(32) uint8_t buf[kSlotSize];

const uint8_t* SlotPtr(uint32_t slot)
{
    return Mapped(kBase + slot * kSlotSize);
}

uint32_t Crc32(const uint8_t* p, uint32_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    while(n--)
    {
        crc ^= *p++;
        for(int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

// A valid record in the slot, of either version, read into out (a version 1
// record gets its keys at 0).
bool ReadValid(const uint8_t* slot, Record& out)
{
    memcpy(&out, slot, sizeof(out));
    if(out.magic != kMagic)
        return false;
    if(out.version == kVersion && out.size == sizeof(Record))
        return out.crc == Crc32(slot, offsetof(Record, crc));
    if(out.version == kVersion1 && out.size == kSizeV1)
    {
        uint32_t crc;
        memcpy(&crc, slot + kCrcOffsetV1, sizeof(crc));
        if(crc != Crc32(slot, kCrcOffsetV1))
            return false;
        memset(out.model_key, 0, sizeof(out.model_key));
        out.crc = 0;
        return true;
    }
    return false;
}

bool Blank(uint32_t slot)
{
    const uint8_t* p = SlotPtr(slot);
    for(uint32_t i = 0; i < kSlotSize; i++)
        if(p[i] != 0xFF)
            return false;
    return true;
}

} // namespace

bool Load(Record& out)
{
    bool     found = false;
    uint32_t best  = 0;
    for(uint32_t s = 0; s < kSlots; s++)
    {
        Record r;
        if(!ReadValid(SlotPtr(s), r))
            continue;
        if(!found || (int32_t)(r.seq - last_seq) > 0)
        {
            found    = true;
            best     = s;
            last_seq = r.seq;
            out      = r;
        }
    }
    next_slot = found ? (best + 1) % kSlots : 0;
    return found;
}

bool Save(Record& rec)
{
    const uint32_t t0 = daisy::System::GetNow();
    rec.magic   = kMagic;
    rec.version = kVersion;
    rec.size    = sizeof(Record);
    rec.seq     = last_seq + 1;
    rec.crc     = Crc32(reinterpret_cast<const uint8_t*>(&rec), offsetof(Record, crc));
    memset(buf, 0xFF, sizeof(buf));
    memcpy(buf, &rec, sizeof(rec));

    bool ok = false;
    // A few tries: a slot that won't verify (worn or disturbed) is skipped.
    for(int attempt = 0; attempt < 4 && !ok; attempt++)
    {
        const uint32_t slot        = next_slot;
        const bool     sector_head = slot % kSlotsPerSector == 0;
        if(!sector_head && !Blank(slot))
        {
            // Someone else's bytes here: move on to the next sector, which
            // gets erased. It only holds older records.
            next_slot = (slot / kSlotsPerSector + 1) * kSlotsPerSector % kSlots;
            continue;
        }
        const uint32_t offset = kBase - flash_raw::kMappedBase + slot * kSlotSize;
        flash_raw::Write(offset, sector_head, buf, sizeof(Record));
        next_slot = (slot + 1) % kSlots;
        ok        = memcmp(SlotPtr(slot), buf, sizeof(Record)) == 0;
    }
    if(ok)
        last_seq = rec.seq;
    save_ms = daisy::System::GetNow() - t0;
    return ok;
}

uint32_t LastSaveMs()
{
    return save_ms;
}

} // namespace storage
} // namespace t3k_pedal
