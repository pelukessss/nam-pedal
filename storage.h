// Presets and settings kept in the QSPI flash (step 3).
//
// Where: the last 256 KB of the chip, 0x907C0000-0x907FFFFF. The Daisy
// bootloader's DFU only exposes 0x90000000-0x907BFFFF (firmware from
// 0x90040000, TONE3000 model bank from 0x90600000), so neither a firmware
// update nor loading models with the TONE3000 app touches these settings, and
// the bank's format stays exactly the TONE3000 one.
//
// How: a log. Each save writes the whole record (globals, last preset, the 8
// presets) into the next free 512-byte slot, with a sequence number and a
// CRC; at boot the newest valid slot wins. A 4 KB sector is erased only when
// the log enters it (every 8 saves), and the newest record is never in the
// sector being erased, so a power cut while saving loses at most that save.
// 64 KB = 128 slots: each sector is erased once every 128 saves.

#pragma once
#include <cstdint>
#include "ui.h"

namespace t3k_pedal {
namespace storage {

constexpr uint32_t kBase     = 0x907C0000UL;
constexpr uint32_t kSize     = 64 * 1024;
constexpr uint32_t kSlotSize = 512;

struct Record
{
    uint32_t magic;
    uint16_t version;
    uint16_t size; // sizeof(Record)
    uint32_t seq;
    Globals  glob;
    uint8_t  current; // last preset used, 0-based
    uint8_t  reserved[3];
    Preset   presets[kNumPresets];
    // Which model each preset's CH 1 and CH 2 use, as the bank entry's key
    // (ModelKey in preset_io.h: its TONE3000 or local file ids), so the
    // presets find their models again when the companion app reorders the
    // bank. 0 = unknown: the index in Preset::model stands. Version 2.
    uint32_t model_key[kNumPresets][2];
    uint32_t crc; // CRC-32 of everything before it
};
static_assert(sizeof(Record) <= kSlotSize, "Record must fit a slot");

// Scans the log. Returns true and fills out with the newest valid record;
// false when there is none (first boot, or after an erase), leaving out alone.
// A version 1 record (before the model keys) is read with its keys at 0.
bool Load(Record& out);

// Writes rec (seq and crc are filled in) to the next slot. The caller must
// have muted the audio: see flash_raw.h. Returns false if the write didn't
// verify; the previous record stays valid.
bool Save(Record& rec);

// Duration of the last Save in ms, for the log.
uint32_t LastSaveMs();

} // namespace storage
} // namespace t3k_pedal
