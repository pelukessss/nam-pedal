// Stand-in for libDaisy's header in host builds of tools/storage_test.cpp.
#pragma once
#include <cstdint>
namespace daisy {
struct System
{
    static uint32_t GetNow() { return 0; }
};
} // namespace daisy
