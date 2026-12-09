#pragma once
#include <stdint.h>

#define ARLDMIC_MACH_SERVICE "com.thinkbook.arldmicd"
#define ARLDMIC_SHM_MAGIC    0x41524C4Du  /* 'ARLM' */
#define ARLDMIC_SHM_HEADER   4096u

struct ArlDmicShm {
    uint32_t magic, version;
    uint32_t ringBytes, frameBytes, rate, channels;
    volatile uint32_t seq;         /* seqlock: odd while updating */
    volatile uint32_t epoch;       /* changes on DMA restart */
    volatile uint32_t state;       /* 0 stopped, 1 running, 2 silent */
    uint32_t pad;
    volatile uint64_t laps;        /* hardware ring wrap counter */
    volatile uint64_t lapHostTime; /* mach_absolute_time when ring frame 0 was written */
    volatile uint64_t written;     /* total frames copied into ring */
};
