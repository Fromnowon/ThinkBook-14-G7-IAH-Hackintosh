#pragma once

// GXTP5100 27c6:01e9, firmware 0203: PTP report 4 has five 7-byte slots.
struct GoodixReportFix {
    unsigned x, y, finger;
    unsigned long long time;
    bool valid;
    static unsigned word(const unsigned char *p) { return p[0] | (unsigned(p[1]) << 8); }
    static unsigned distance(unsigned a, unsigned b) { return a > b ? a - b : b - a; }
    unsigned apply(unsigned char *p, unsigned len, unsigned long long nowNs) {
        if (len != 40 || p[0] != 4 || p[38] != 1 || (p[1] & 3) != 3) {
            valid = false; return 0;
        }
        for (unsigned i = 1; i < 5; ++i) if (p[1 + 7*i] & 2) { valid = false; return 0; }
        unsigned nx = word(p+2), ny = word(p+4), id = p[1] >> 4, mask = 0;
        if (nx > 4149 || ny > 2147) { valid = false; return 0; }
        if (valid && id == finger && nowNs > time && nowNs-time <= 20000000ULL) {
            if (x >= 256 && nx == (x & 255) && distance(y,ny) < 128) mask = 1;
            if (y >= 256 && ny == (y & 255) && distance(x,nx) < 128) mask = 2;
        }
        if (mask == 1) p[3] = static_cast<unsigned char>(x >> 8);
        if (mask == 2) p[5] = static_cast<unsigned char>(y >> 8);
        // Retain raw, not repaired, history: never latch a real move to the edge.
        valid = true; x = nx; y = ny; finger = id; time = nowNs;
        return mask;
    }
};
