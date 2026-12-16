// MIDI byte parser for the pedal (step 5): Program Change and Control Change
// only, with running status. Realtime bytes (clock, start, stop...) can
// arrive anywhere and are skipped without breaking a message; SysEx and the
// other system messages are skipped. Header-only so tools/midi_test.cpp can
// check it on a PC.

#pragma once
#include <cstdint>

namespace t3k_pedal {
namespace midi {

struct Message
{
    enum class Kind : uint8_t
    {
        PROGRAM_CHANGE,
        CONTROL_CHANGE,
    };
    Kind    kind;
    uint8_t channel; // 1..16
    uint8_t number;  // program, or controller
    uint8_t value;   // controller value (0 for a program change)
};

class Parser
{
  public:
    // Feeds one byte; returns true and fills out when it completes a PC or CC.
    bool Feed(uint8_t b, Message& out)
    {
        if(b >= 0xF8) // realtime: no effect on the parser's state
            return false;
        if(b & 0x80)
        {
            data_n_ = 0;
            if(b < 0xF0)
            {
                status_ = b;
                need_   = ((b & 0xF0) == 0xC0 || (b & 0xF0) == 0xD0) ? 1 : 2;
            }
            else
            {
                status_ = 0; // SysEx and system common: skip their data
            }
            return false;
        }
        if(status_ == 0)
            return false; // data with no (channel) status, e.g. inside SysEx
        data_[data_n_++] = b;
        if(data_n_ < need_)
            return false;
        data_n_ = 0; // running status: the next data bytes reuse status_
        const uint8_t type = status_ & 0xF0;
        out.channel        = (uint8_t)((status_ & 0x0F) + 1);
        if(type == 0xC0)
        {
            out.kind   = Message::Kind::PROGRAM_CHANGE;
            out.number = data_[0];
            out.value  = 0;
            return true;
        }
        if(type == 0xB0)
        {
            out.kind   = Message::Kind::CONTROL_CHANGE;
            out.number = data_[0];
            out.value  = data_[1];
            return true;
        }
        return false;
    }

  private:
    uint8_t status_ = 0;
    uint8_t need_   = 0;
    uint8_t data_[2] = {0, 0};
    uint8_t data_n_  = 0;
};

} // namespace midi
} // namespace t3k_pedal
