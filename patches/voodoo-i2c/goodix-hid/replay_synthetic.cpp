// Run independently of the captured-trace replay in replay.cpp.
// c++ -std=c++11 -Wall -Wextra -Werror replay_synthetic.cpp -o replay_synthetic
#ifdef NDEBUG
#error "These tests require assertions. Compile without NDEBUG."
#endif
#include "GoodixReportFix.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

static void frame(unsigned char *p, unsigned x, unsigned y, unsigned id = 0) {
    std::memset(p, 0, 40);
    p[0] = 4;
    p[1] = static_cast<unsigned char>((id << 4) | 3);
    p[2] = x & 255;
    p[3] = x >> 8;
    p[4] = y & 255;
    p[5] = y >> 8;
    p[38] = 1;
}

int main() {
    unsigned tests = 0;
    for (unsigned scenario = 0; scenario < 17; ++scenario) {
        GoodixReportFix fix{};
        unsigned char p[40], before[40];
        frame(p, 2016, 849);
        assert(!fix.apply(p, sizeof(p), 1));
        frame(p, 224, 849);
        unsigned long long now = 6000001;
        unsigned len = sizeof(p), expected = 0;
        switch (scenario) {
            case 0: expected = 1; break;                         // X high byte lost
            case 1: frame(p, 2016, 81); expected = 2; break;    // Y high byte lost
            case 2: p[1] = 1; break;                            // Inactive contact
            case 3: p[1] = 19; break;                           // New finger ID
            case 4: p[38] = 2; break;                           // Multiple contacts
            case 5: p[8] = 3; break;                            // Another active slot
            case 6: p[0] = 1; break;                            // Other report ID
            case 7: p[5] = 2; break;                            // Large Y movement
            case 8: len = 39; break;                            // Short report
            case 9: now = 20000002; break;                      // 20 ms + 1 ns
            case 10: now = 20000001; expected = 1; break;       // Exactly 20 ms
            case 11: now = 1; break;                            // Same timestamp
            case 12: frame(p, 4150, 849); break;                // X out of range
            case 13: frame(p, 224, 2148); break;                // Y out of range
            case 14: frame(p, 224, 977); break;                 // Y delta 128
            case 15: frame(p, 224, 976); expected = 1; break;   // Y delta 127
            case 16: frame(p, 1980, 801); break;                // Ordinary motion
        }
        std::memcpy(before, p, sizeof(p));
        const auto mask = fix.apply(p, len, now);
        assert(mask == expected);
        if (mask == 1) assert(fix.word(p + 2) == 2016);
        if (mask == 2) assert(fix.word(p + 4) == 849);
        for (unsigned j = 0; j < sizeof(p); ++j) {
            assert(before[j] == p[j] || (mask == 1 && j == 3) || (mask == 2 && j == 5));
        }
        ++tests;
    }

    // A second report at the edge must use the raw previous position.
    GoodixReportFix fix{};
    unsigned char p[40];
    frame(p, 2016, 849);
    assert(!fix.apply(p, sizeof(p), 1));
    frame(p, 224, 849);
    assert(fix.apply(p, sizeof(p), 6000001) == 1);
    frame(p, 224, 849);
    assert(!fix.apply(p, sizeof(p), 12000001) && p[3] == 0);
    ++tests;
    std::printf("Synthetic tests passed: %u\n", tests);
}
