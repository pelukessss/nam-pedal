// Host stand-in for the pedal's serial preset commands, for the app's
// scripts/verify-presets.ts: reads '#' lines on stdin like the firmware, and
// at #END answers and prints the dump the firmware's 'P' would print.
//
//   g++ -std=c++17 -I. -Itools/host tools/preset_io_cli.cpp preset_io.cpp
//       ui.cpp canvas.cpp fonts.cpp -o /tmp/preset_io_cli
//   cd app && node scripts/verify-presets.ts /tmp/preset_io_cli

#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>

#include "preset_io.h"

using namespace t3k_pedal;
using namespace t3k_pedal::preset_io;

int main()
{
    Staging st;
    for(int i = 0; i < kNumPresets; i++)
    {
        st.presets[i] = Preset::Default(i, 4);
        st.key[i][0] = st.key[i][1] = 0;
    }
    std::string line;
    bool        failed = false;
    char        err[48];
    while(std::getline(std::cin, line))
    {
        Cmd cmd;
        if(!ParseLine(line.c_str(), st, cmd, err, sizeof(err)) && !failed)
        {
            failed = true;
            printf("T3K-WRITE-ERR %s\n", err);
        }
        if(cmd != Cmd::END || failed)
            continue;
        printf("T3K-WRITE-OK\nT3K-PRESETS-BEGIN\n");
        char buf[kMaxLine + 64];
        FormatHeader(buf, sizeof(buf), 0, 4, "host");
        printf("%s\n", buf);
        FormatGlobals(buf, sizeof(buf), st.glob);
        printf("%s\n", buf);
        for(int i = 0; i < kNumPresets; i++)
        {
            FormatPreset(buf, sizeof(buf), i, st.presets[i], st.key[i][0], st.key[i][1]);
            printf("%s\n", buf);
        }
        printf("T3K-PRESETS-END\n");
    }
    return failed ? 1 : 0;
}
