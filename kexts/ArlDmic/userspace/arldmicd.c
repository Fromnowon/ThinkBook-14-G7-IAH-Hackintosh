// arldmicd.c - ThinkBook 14 G7+ IAH (Arrow Lake-H 8086:7728, ACE 1.5) root 音频桥接守护进程
// 职责：
//   1. 监听 Mach Service com.thinkbook.arldmicd（仅放行 _coreaudiod 与 root）。
//   2. 收到 CoreAudio 插件 "start" 时：唤醒 ACE 1.5、加载 Intel 签名 sof-arl.ri、建立 PDM0 48kHz 2ch IPC4 管线、
//      启动空闲 Capture 流 SD05(tag=6)，每 2ms 轮询硬件 LPIB 同步环形缓冲与零时间戳给 xpc_shmem。
//   3. 收到最后一个 "stop" 或连接断开时：优雅停流、删除管线并关断 ACE DSP 核（绝不触碰 PPCTL.GPROCEN，零影响扬声器）。

#include "ArlDmicShared.h"
#include "protocol.h"

#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreAudio/CoreAudio.h>
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <sys/mman.h>
#include <pwd.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <os/log.h>

#define LOG(fmt, ...) os_log(OS_LOG_DEFAULT, "arldmicd: " fmt, ##__VA_ARGS__)

static const char *kFwPath = "/Library/Application Support/ArlDmic/sof-arl.ri";
static const uint32_t kClStreamIdx  = 11; // SD11 (out), AppleHDA uses SD10
static const uint32_t kClStreamTag  = 2;
static const uint32_t kCapStreamIdx = 5;  // SD05 (in),  AppleHDA uses SD00
static const uint32_t kCapStreamTag = 6;
static const uint32_t kRingBytes    = 131072; // 128 KiB = 16384 frames = 341.33 ms @ 48kHz 2ch 32-bit
static const uint32_t kFrameBytes   = 8;
static const uint32_t kRate         = 48000;
static const uint32_t kModCopier    = 5;
static const uint32_t kPplId        = 0;
static const uint32_t kSpkPplId     = 1;  // 全双工 HDA 扬声器直通管线（SD10 -> PPLC10）
static const uint32_t kSpkStreamIdx = 10; // AppleHDA 主输出流 SD10

// Intel 官方 fir_int32_04_4318_5100_010_095 (mfir=4, len=195, add_shift=2) 前半对称系数（0..97），对称展开为 195 阶
static const int32_t kFir4Half[98] = {
    111466, 733409, 1749250, 3319696, 5129378,
    6676209, 7309490, 6506584, 4154756, 734975,
    -2729377, -4998637, -5126868, -2945573, 726080,
    4306371, 6084832, 5022201, 1343898, -3405897,
    -6962146, -7384707, -4083477, 1706504, 7322247,
    9858386, 7634375, 1218279, -6584983, -11909667,
    -11705999, -5426216, 4387589, 13057254, 15953274,
    10914694, -336708, -12649310, -19740590, -17350504,
    -5691816, 10168034, 22423979, 24315225, 13770305,
    -5012695, -23099234, -30992981, -23541145, -3074594,
    21044646, 36602258, 34627991, 14410179, -15304906,
    -39942350, -46136506, -28837515, 5227124, 39904111,
    57125295, 46160603, 9951610, -35069112, -66221384,
    -65802058, -30833475, 23892424, 71729303, 86873627,
    57925919, -4643620, -71630929, -108312985, -91957579,
    -25024430, 63233146, 128873180, 134384678, 69003997,
    -42277605, -146972769, -188542432, -135065835, 625004,
    160544910, 263771211, 243538822, 83417905, -164654723,
    -391259178, -468017530, -299941690, 129616412, 741218294,
    1378462855, 1858765025, 2037199780,
};

static dispatch_queue_t gQ;
static io_connect_t gConn = IO_OBJECT_NULL;
static mach_vm_address_t gKringAddr = 0;
static mach_vm_size_t gKringSize = 0;
static const uint8_t *gKring = NULL;

static struct ArlDmicShm *gShm = NULL;
static uint8_t *gSring = NULL;
static size_t gShmSize = 0;

static int gClients = 0;
static dispatch_source_t gPump = NULL;
static uint32_t gEpoch = 0;
static uint32_t gPos = 0;
static uint32_t gPrevLpib = 0;
static uint64_t gLaps = 0;
static uint64_t gLapHostTime = 0;
static uint64_t gWritten = 0;
static uint32_t gStallTicks = 0;
static double gTicksPerFrame = 0.0;
static uid_t gAudioUid = (uid_t)-1;
static bool gBridgeDecoupled = false;
static bool gBridgeOn = false;
static uint32_t gBridgeFmt = 0;
static dispatch_queue_t gCaQ = NULL; // 独立异步队列访问 CoreAudio，严禁在 XPC 同步回复路径内回调 coreaudiod 防死锁

static bool bridgeCtl(uint32_t decouple, uint32_t linkRun, uint32_t tag, uint32_t fmt) {
    if (gConn == IO_OBJECT_NULL) return false;
    struct ArlBridgeCtlReq req = { kSpkStreamIdx, decouple, linkRun, tag, fmt };
    return IOConnectCallStructMethod(gConn, kArlDmicCmdBridgeCtl, &req, sizeof(req), NULL, NULL) == KERN_SUCCESS;
}

static AudioDeviceID findAppleHdaOutput(void) {
    AudioObjectPropertyAddress pa = { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    UInt32 sz = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &pa, 0, NULL, &sz) != 0 || sz < sizeof(AudioDeviceID)) return kAudioObjectUnknown;
    UInt32 n = sz / sizeof(AudioDeviceID);
    AudioDeviceID *devs = (AudioDeviceID *)malloc(sz);
    if (!devs) return kAudioObjectUnknown;
    AudioDeviceID found = kAudioObjectUnknown;
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &pa, 0, NULL, &sz, devs) == 0) {
        AudioObjectPropertyAddress ua = { kAudioDevicePropertyDeviceUID, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        for (UInt32 i = 0; i < n; i++) {
            CFStringRef uid = NULL;
            UInt32 usz = sizeof(uid);
            if (AudioObjectGetPropertyData(devs[i], &ua, 0, NULL, &usz, &uid) == 0 && uid) {
                if (CFStringHasPrefix(uid, CFSTR("AppleHDAEngineOutput:"))) {
                    found = devs[i];
                    CFRelease(uid);
                    break;
                }
                CFRelease(uid);
            }
        }
    }
    free(devs);
    return found;
}

static void asyncEnsureHda48k(bool forceToggle) {
    if (!gCaQ) return;
    dispatch_async(gCaQ, ^{
        AudioDeviceID dev = findAppleHdaOutput();
        if (dev == kAudioObjectUnknown) return;
        AudioObjectPropertyAddress srA = { kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        Float64 cur = 0;
        UInt32 sz = sizeof(cur);
        if (AudioObjectGetPropertyData(dev, &srA, 0, NULL, &sz, &cur) != 0) return;
        if (forceToggle) {
            Float64 tmp = (cur == 48000.0) ? 44100.0 : 48000.0;
            AudioObjectSetPropertyData(dev, &srA, 0, NULL, sizeof(tmp), &tmp);
            usleep(120000);
            Float64 target = 48000.0;
            AudioObjectSetPropertyData(dev, &srA, 0, NULL, sizeof(target), &target);
            LOG("refreshed AppleHDAEngineOutput to 48000 Hz");
        } else if (cur != 48000.0) {
            Float64 target = 48000.0;
            AudioObjectSetPropertyData(dev, &srA, 0, NULL, sizeof(target), &target);
            LOG("aligned AppleHDAEngineOutput %.0f -> 48000 Hz for full-duplex bridge", cur);
        }
    });
}

static void initTimebase(void) {
    mach_timebase_info_data_t tb;
    mach_timebase_info(&tb);
    double nsPerFrame = 1e9 / (double)kRate;
    gTicksPerFrame = nsPerFrame * (double)tb.denom / (double)tb.numer;
}

static bool ensureKextOpen(void) {
    if (gConn != IO_OBJECT_NULL) return true;
    io_service_t svc = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching(ARL_DMIC_SERVICE_NAME));
    if (!svc) return false;
    io_connect_t c = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 0, &c);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS) return false;
    gConn = c;
    if (!gShm) {
        gShmSize = ARLDMIC_SHM_HEADER + kRingBytes;
        gShm = mmap(NULL, gShmSize, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);
        if (gShm == MAP_FAILED) { gShm = NULL; IOServiceClose(gConn); gConn = IO_OBJECT_NULL; return false; }
        gSring = (uint8_t *)gShm + ARLDMIC_SHM_HEADER;
        gShm->magic = ARLDMIC_SHM_MAGIC;
        gShm->version = 1;
        gShm->ringBytes = kRingBytes;
        gShm->frameBytes = kFrameBytes;
        gShm->rate = kRate;
        gShm->channels = 2;
    }
    LOG("opened ArlDmic UserClient");
    return true;
}

static void unmapKring(void) {
    if (gKringAddr && gConn != IO_OBJECT_NULL) {
        IOConnectUnmapMemory64(gConn, 0, mach_task_self(), gKringAddr);
    }
    gKringAddr = 0;
    gKringSize = 0;
    gKring = NULL;
}

static int sendIpc4(uint32_t primary, uint32_t ext, const void *payload, uint32_t len) {
    struct ArlIpc4Req req;
    memset(&req, 0, sizeof(req));
    req.primary = primary;
    req.extension = ext;
    req.tx_size = len;
    req.timeout_ms = 1000;
    if (payload && len > 0 && len <= ARL_DMIC_MAX_IPC_DATA) {
        memcpy(req.tx_data, payload, len);
    }
    struct ArlIpc4Resp resp;
    size_t outSz = sizeof(resp);
    kern_return_t kr = IOConnectCallStructMethod(gConn, kArlDmicCmdSendIpc4, &req, sizeof(req), &resp, &outSz);
    if (kr != KERN_SUCCESS || resp.status != 0 || (resp.reply_primary & 0xFFFFFFu) != 0) {
        LOG("IPC4 %08x:%08x failed kr=0x%x st=%d reply=%08x", primary, ext, kr, resp.status, resp.reply_primary);
        return -1;
    }
    return 0;
}

static void appendU32(uint8_t *buf, uint32_t *off, uint32_t v) {
    memcpy(buf + *off, &v, 4);
    *off += 4;
}

static void packAudioFmtRate(uint8_t *buf, uint32_t *off, uint32_t sr) {
    // sr Hz, 32-bit, ch_map=0xFFFFFF10, STEREO(1), INTERLEAVED(0), 2ch|32vbits|SIGNED_INT(2)
    uint32_t fmtCfg = 2u | (32u << 8) | (2u << 16);
    appendU32(buf, off, sr);
    appendU32(buf, off, 32);
    appendU32(buf, off, 0xFFFFFF10u);
    appendU32(buf, off, 1);
    appendU32(buf, off, 0);
    appendU32(buf, off, fmtCfg);
}

static int normInt32(int32_t val) {
    int c = 0;
    for (; val != -1 && val != 0; c++) val >>= 1;
    return 31 - c;
}

static uint32_t buildDmicBlob(uint8_t *out) {
    // 38.4 MHz XTAL / clkdiv=10 = 3.84 MHz PDM (高性能模式, OSR=80) / mcic=20 / mfir=4 = 48.000 kHz
    // 严格按 Intel alsa_dmic_process.c 定点算法与 ACE 1.5 (driver_version>=4) OUTCONTROL0 (BFTH=0, TH=3) 生成
    uint32_t o = 0;
    const uint32_t clkdiv = 10, mcic = 20, mfir = 4, firLen = 195;
    const int firAddShift = 2;
    const int32_t gCic = (int32_t)(mcic * mcic * mcic * mcic * mcic); // 3,200,000
    const int bitsCic = 32 - normInt32(gCic);                         // 23
    const int cicShift = bitsCic - 22;                                // 1
    const int64_t firInMax = (1LL << 21) - 1;                         // 2,097,151
    const int64_t cicOutMax = (cicShift >= 0) ? (gCic >> cicShift) : (gCic << -cicShift);
    const int32_t gainToFir = (int32_t)((firInMax << 28) / cicOutMax);
    const int32_t amax = kFir4Half[97];                               // 2,037,199,780
    const int32_t newAmax = (int32_t)(((((int64_t)amax * gainToFir) >> (31 + 28 - 28 - 1)) + 1) >> 1);
    const int shift = 31 - 28 - normInt32(newAmax);                   // 1
    const int firShift = -shift + firAddShift;                        // 1
    const int32_t firScale = (shift < 0) ? (gainToFir << -shift) : (gainToFir >> shift);

    // gtw_attributes + ts_group[4] + clock_on_delay
    appendU32(out, &o, 0);
    appendU32(out, &o, 0xFFFFFF10u);
    appendU32(out, &o, 0xFFFFFFFFu);
    appendU32(out, &o, 0xFFFFFFFFu);
    appendU32(out, &o, 0xFFFFFFFFu);
    appendU32(out, &o, 0);
    // channel_ctrl_mask=0x01 (FIFO0), clock_source=0 (38.4MHz XTAL)
    appendU32(out, &o, 0x00000001u);
    // OUTCONTROL0 (ACE 1.5): BFTH=0, OF=2(S32), IPM=1, IPM_SOURCE_1=0(PDM0), IPM_SOURCE_MODE=1(stereo), TH=3
    uint32_t outctl = (0u << 20) | (2u << 18) | (1u << 15) | (0u << 13) | (1u << 6) | 3u;
    appendU32(out, &o, outctl);
    // pdm_ctrl_mask: PDM0
    appendU32(out, &o, 1u);
    // pdm_ctrl_cfg[0]
    uint32_t cicCtrl = (1u << 15) | (1u << 14);
    uint32_t cicCfg  = ((uint32_t)(cicShift + 8) << 24) | ((mcic - 1u) << 8);
    uint32_t micCtrl = ((clkdiv - 2u) << 8) | 0x3u;
    appendU32(out, &o, cicCtrl);
    appendU32(out, &o, cicCfg);
    appendU32(out, &o, 0);
    appendU32(out, &o, micCtrl);
    appendU32(out, &o, 0); appendU32(out, &o, 0); appendU32(out, &o, 0); appendU32(out, &o, 0);
    // fir_config[0] (FIFO A): START(7)|DCCOMP(4)|STEREO(0)
    appendU32(out, &o, (1u << 7) | (1u << 4) | (1u << 0));
    appendU32(out, &o, ((mfir - 1u) << 16) | (((uint32_t)firShift & 0xFu) << 8) | (firLen - 1u));
    for (int i = 0; i < 6; i++) appendU32(out, &o, 0);
    // fir_config[1] (FIFO B dummy)
    for (int i = 0; i < 8; i++) appendU32(out, &o, 0);
    // 195 对称 FIR 系数 + 1 dummy for FIFO B
    for (uint32_t i = 0; i < firLen; i++) {
        uint32_t idx = (i < 98) ? i : (firLen - 1 - i);
        int64_t prod = (int64_t)kFir4Half[idx] * (int64_t)firScale;
        int32_t ci = (int32_t)(((prod >> (31 + 28 - 19 - 1)) + 1) >> 1);
        if (ci < -524288) ci = -524288;
        if (ci >  524287) ci =  524287;
        appendU32(out, &o, (uint32_t)ci & 0xFFFFFu);
    }
    appendU32(out, &o, 0);
    return o;
}

static uint32_t buildCopierPayloadRate(uint8_t *out, uint32_t nodeId, uint32_t sr, uint32_t ibs, uint32_t dmaBufSz, const uint8_t *cfgBlob, uint32_t cfgLen) {
    uint32_t o = 0;
    appendU32(out, &o, 0);
    appendU32(out, &o, ibs);
    appendU32(out, &o, ibs);
    appendU32(out, &o, 0);
    packAudioFmtRate(out, &o, sr);
    packAudioFmtRate(out, &o, sr);
    appendU32(out, &o, 0);
    appendU32(out, &o, nodeId);
    appendU32(out, &o, dmaBufSz);
    appendU32(out, &o, cfgLen / 4);
    memcpy(out + o, cfgBlob, cfgLen);
    o += cfgLen;
    return o;
}

static uint32_t buildCopierPayload(uint8_t *out, uint32_t nodeId, uint32_t dmaBufSz, const uint8_t *cfgBlob, uint32_t cfgLen) {
    return buildCopierPayloadRate(out, nodeId, 48000, 384, dmaBufSz, cfgBlob, cfgLen);
}

static void spkBridgeStop(void) {
    if (!gBridgeOn) return;
    sendIpc4((19u << 24) | (kSpkPplId << 16) | 3u, 0, NULL, 0); // PAUSED
    sendIpc4((19u << 24) | (kSpkPplId << 16) | 2u, 0, NULL, 0); // RESET
    sendIpc4((18u << 24) | (kSpkPplId << 16), 0, NULL, 0);      // DELETE
    bridgeCtl(1, 0, 0, 0);
    gBridgeOn = false;
    gBridgeFmt = 0;
    LOG("speaker bridge stopped");
}

static void spkBridgeStart(uint32_t sdCtl, uint32_t sdFmt) {
    uint32_t tag = (sdCtl >> 20) & 0xFu;
    if (tag == 0 || tag > 15) return;
    uint32_t sr = (sdFmt & 0x4000u) ? 44100u : 48000u;
    uint32_t ibs = (sr == 44100u) ? 352u : 384u;

    if (!bridgeCtl(1, 1, tag, sdFmt & 0xFFFFu)) return;

    uint32_t gtwAttr = 0;
    uint8_t payload[256];
    if (sendIpc4((17u << 24) | (kSpkPplId << 16) | 64u, 0, NULL, 0) != 0) goto fail;
    uint32_t pHost = buildCopierPayloadRate(payload, (0u << 8) | (tag - 1u), sr, ibs, ibs * 4, (const uint8_t *)&gtwAttr, 4);
    if (sendIpc4((1u << 30) | (0u << 24) | (2u << 16) | kModCopier, (kSpkPplId << 16) | (pHost / 4), payload, pHost) != 0) goto fail_del;
    uint32_t pLink = buildCopierPayloadRate(payload, (8u << 8) | (tag - 1u), sr, ibs, ibs * 4, (const uint8_t *)&gtwAttr, 4);
    if (sendIpc4((1u << 30) | (0u << 24) | (3u << 16) | kModCopier, (kSpkPplId << 16) | (pLink / 4), payload, pLink) != 0) goto fail_del;
    if (sendIpc4((1u << 30) | (5u << 24) | (2u << 16) | kModCopier, (3u << 16) | kModCopier, NULL, 0) != 0) goto fail_del;
    if (sendIpc4((19u << 24) | (kSpkPplId << 16) | 3u, 0, NULL, 0) != 0) goto fail_del;
    if (sendIpc4((19u << 24) | (kSpkPplId << 16) | 4u, 0, NULL, 0) != 0) goto fail_del;

    gBridgeOn = true;
    gBridgeFmt = sdFmt & 0xFFFFu;
    LOG("speaker full-duplex bridge RUNNING (SD10 tag=%u fmt=0x%04x sr=%u)", tag, gBridgeFmt, sr);
    return;

fail_del:
    sendIpc4((18u << 24) | (kSpkPplId << 16), 0, NULL, 0);
fail:
    bridgeCtl(1, 0, 0, 0);
}

static void spkBridgeTick(uint32_t sdCtl, uint32_t sdFmt) {
    if (!gBridgeDecoupled) return;
    bool run = (sdCtl & 0x2u) != 0;
    uint32_t fmt = sdFmt & 0xFFFFu;
    if (run && !gBridgeOn) {
        spkBridgeStart(sdCtl, fmt);
    } else if (!run && gBridgeOn) {
        spkBridgeStop();
    } else if (run && gBridgeOn && fmt != gBridgeFmt) {
        spkBridgeStop();
        spkBridgeStart(sdCtl, fmt);
    }
}

static bool hardwareStart(void) {
    if (!ensureKextOpen()) return false;

    // 1. Boot ACE 1.5 with sof-arl.ri
    struct ArlBootReq breq;
    memset(&breq, 0, sizeof(breq));
    strncpy(breq.fw_path, kFwPath, sizeof(breq.fw_path) - 1);
    breq.cl_stream_idx = kClStreamIdx;
    breq.cl_stream_tag = kClStreamTag;
    breq.timeout_ms = 2500;
    struct ArlBootResp bresp;
    size_t bsz = sizeof(bresp);
    kern_return_t kr = IOConnectCallStructMethod(gConn, kArlDmicCmdBootDsp, &breq, sizeof(breq), &bresp, &bsz);
    if (kr != KERN_SUCCESS || bresp.status != 0) {
        LOG("DSP boot failed kr=0x%x st=%d step=%u rom=%08x/%08x", kr, bresp.status, bresp.failed_step, bresp.rom_sts, bresp.rom_err);
        return false;
    }
    LOG("DSP booted in %u ms (FW_READY=%08x)", bresp.elapsed_ms, bresp.fw_ready_primary);

    // 2. CREATE_PIPELINE (ppl=0, 64 pages)
    if (sendIpc4((17u << 24) | (kPplId << 16) | 64u, 0, NULL, 0) != 0) goto fail_pd;

    // 3. INIT DMIC COPIER (inst=0, node=0x0B00)
    uint8_t dmicBlob[1536];
    uint32_t dmicBlobLen = buildDmicBlob(dmicBlob);
    uint8_t payload[2048];
    uint32_t plen = buildCopierPayload(payload, (11u << 8) | 0u, 384 * 4, dmicBlob, dmicBlobLen);
    if (sendIpc4((1u << 30) | (0u << 24) | (0u << 16) | kModCopier, (kPplId << 16) | (plen / 4), payload, plen) != 0) goto fail_pd;

    // 4. INIT HOST CAPTURE COPIER (inst=1, node=0x0100 | (tag-1))
    uint32_t gtwAttr = 0;
    plen = buildCopierPayload(payload, (1u << 8) | (kCapStreamTag - 1u), 384 * 4, (const uint8_t *)&gtwAttr, 4);
    if (sendIpc4((1u << 30) | (0u << 24) | (1u << 16) | kModCopier, (kPplId << 16) | (plen / 4), payload, plen) != 0) goto fail_pd;

    // 5. BIND DMIC(0) -> HOST(1)
    if (sendIpc4((1u << 30) | (5u << 24) | (0u << 16) | kModCopier, (1u << 16) | kModCopier, NULL, 0) != 0) goto fail_pd;

    // 6. Start HDA Capture Stream SD05 (tag=6, fmt=0x0041)
    struct ArlCaptureStartReq creq = { kCapStreamIdx, kCapStreamTag, 0x0041, kRingBytes, 4096, 1 };
    struct ArlCaptureStat cstat;
    size_t csz = sizeof(cstat);
    kr = IOConnectCallStructMethod(gConn, kArlDmicCmdCaptureStart, &creq, sizeof(creq), &cstat, &csz);
    if (kr != KERN_SUCCESS || !cstat.active) {
        LOG("cap-start failed kr=0x%x", kr);
        goto fail_pd;
    }

    // Map capture ring from kext
    unmapKring();
    kr = IOConnectMapMemory64(gConn, 0, mach_task_self(), &gKringAddr, &gKringSize, kIOMapAnywhere | kIOMapReadOnly);
    if (kr != KERN_SUCCESS || gKringSize < kRingBytes) {
        LOG("map ring failed kr=0x%x size=%llu", kr, (unsigned long long)gKringSize);
        goto fail_cap;
    }
    gKring = (const uint8_t *)(uintptr_t)gKringAddr;

    // 7. SET_PIPELINE_STATE: PAUSED(3) -> RUNNING(4)
    if (sendIpc4((19u << 24) | (kPplId << 16) | 3u, 0, NULL, 0) != 0) goto fail_cap;
    if (sendIpc4((19u << 24) | (kPplId << 16) | 4u, 0, NULL, 0) != 0) goto fail_cap;

    // 8. Decouple SD10 into full-duplex SOF speaker bridge while DSP is active
    if (bridgeCtl(1, 0, 0, 0)) {
        gBridgeDecoupled = true;
        spkBridgeTick(cstat.spk_sd_ctl, cstat.spk_sd_fmt);
    }

    // Initialize ring timeline
    gEpoch++;
    gPos = 0;
    gPrevLpib = 0;
    gLaps = 0;
    gLapHostTime = mach_absolute_time();
    gWritten = 0;
    gStallTicks = 0;
    memset(gSring, 0, kRingBytes);

    __sync_synchronize();
    gShm->seq++; __sync_synchronize();
    gShm->epoch = gEpoch;
    gShm->state = 1;
    gShm->laps = 0;
    gShm->lapHostTime = gLapHostTime;
    gShm->written = 0;
    __sync_synchronize();
    gShm->seq++;

    LOG("hardware capture pipeline RUNNING (epoch=%u)", gEpoch);
    return true;

fail_cap:
    unmapKring();
    IOConnectCallScalarMethod(gConn, kArlDmicCmdCaptureStop, NULL, 0, NULL, NULL);
fail_pd:
    IOConnectCallScalarMethod(gConn, kArlDmicCmdPowerDown, NULL, 0, NULL, NULL);
    return false;
}

static void hardwareStop(void) {
    if (gConn == IO_OBJECT_NULL) return;
    bool spkWasActive = gBridgeOn;
    spkBridgeStop();
    // 优雅停止管线、停流、关断 ACE DSP 核（内核自动停 PPLC[10] 并恢复 SD10 原生耦合态，绝不碰 PPCTL.GPROCEN）
    sendIpc4((19u << 24) | (kPplId << 16) | 3u, 0, NULL, 0); // PAUSED
    sendIpc4((19u << 24) | (kPplId << 16) | 2u, 0, NULL, 0); // RESET
    sendIpc4((18u << 24) | (kPplId << 16), 0, NULL, 0);      // DELETE_PIPELINE
    unmapKring();
    IOConnectCallScalarMethod(gConn, kArlDmicCmdCaptureStop, NULL, 0, NULL, NULL);
    IOConnectCallScalarMethod(gConn, kArlDmicCmdPowerDown, NULL, 0, NULL, NULL);
    gBridgeDecoupled = false;
    if (gShm) {
        gShm->seq++; __sync_synchronize();
        gShm->state = 0;
        __sync_synchronize();
        gShm->seq++;
    }
    // 若停录瞬间扬声器正处于活跃态，异步刷新一次 AppleHDAEngineOutput 确保无缝回切原生耦合态
    if (spkWasActive) {
        asyncEnsureHda48k(true);
    }
    LOG("hardware capture stopped and ACE DSP powered down");
}

static void pumpOnce(void) {
    if (gConn == IO_OBJECT_NULL || !gKring || !gShm) return;
    struct ArlCaptureStat st;
    size_t sz = sizeof(st);
    uint64_t now = mach_absolute_time();
    kern_return_t kr = IOConnectCallStructMethod(gConn, kArlDmicCmdCaptureStat, NULL, 0, &st, &sz);
    if (kr != KERN_SUCCESS || !st.active) return;

    uint32_t lp = st.lpib % kRingBytes;
    lp -= lp % kFrameBytes;

    if (lp == gPrevLpib) {
        if (++gStallTicks >= 150) { // ~300 ms 停滞自恢复（如睡醒后重启管线）
            LOG("DMA stall detected (lpib=%u rom=%08x/%08x), restarting pipeline", lp, st.hfflgpxqwy, st.hfflgpxqwy_err);
            hardwareStop();
            hardwareStart();
            return;
        }
    } else {
        gStallTicks = 0;
        if (lp < gPrevLpib) {
            gLaps++;
            uint64_t framesPastWrap = lp / kFrameBytes;
            gLapHostTime = now - (uint64_t)((double)framesPastWrap * gTicksPerFrame);
        } else if (gLaps == 0 && gWritten == 0 && lp > 0) {
            uint64_t framesNow = lp / kFrameBytes;
            gLapHostTime = now - (uint64_t)((double)framesNow * gTicksPerFrame);
        }
        gPrevLpib = lp;
    }

    while (gPos != lp) {
        uint32_t end = (lp > gPos) ? lp : kRingBytes;
        memcpy(gSring + gPos, gKring + gPos, end - gPos);
        gWritten += (end - gPos) / kFrameBytes;
        gPos = (end >= kRingBytes) ? 0 : end;
    }

    __sync_synchronize();
    gShm->seq++; __sync_synchronize();
    gShm->epoch = gEpoch;
    gShm->state = 1;
    gShm->laps = gLaps;
    gShm->lapHostTime = gLapHostTime;
    gShm->written = gWritten;
    __sync_synchronize();
    gShm->seq++;

    spkBridgeTick(st.spk_sd_ctl, st.spk_sd_fmt);
}

static int64_t doStart(void) {
    if (gClients == 0) {
        if (!hardwareStart()) return -1;
        gPump = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, gQ);
        dispatch_source_set_timer(gPump, dispatch_time(DISPATCH_TIME_NOW, 0), 2 * NSEC_PER_MSEC, 200 * NSEC_PER_USEC);
        dispatch_source_set_event_handler(gPump, ^{ pumpOnce(); });
        dispatch_resume(gPump);
    }
    gClients++;
    return 0;
}

static void doStop(void) {
    if (gClients <= 0) return;
    if (--gClients == 0) {
        if (gPump) { dispatch_source_cancel(gPump); gPump = NULL; }
        hardwareStop();
    }
}

static bool peerAllowed(xpc_connection_t peer) {
    uid_t u = xpc_connection_get_euid(peer);
    return u == gAudioUid || u == 0;
}

int main(void) {
    initTimebase();
    struct passwd *pw = getpwnam("_coreaudiod");
    if (pw) gAudioUid = pw->pw_uid;

    gQ = dispatch_queue_create(ARLDMIC_MACH_SERVICE,
                               dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INTERACTIVE, 0));
    gCaQ = dispatch_queue_create("com.thinkbook.arldmicd.ca", DISPATCH_QUEUE_SERIAL);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC), gCaQ, ^{ asyncEnsureHda48k(false); });
    xpc_connection_t listener = xpc_connection_create_mach_service(ARLDMIC_MACH_SERVICE, gQ, XPC_CONNECTION_MACH_SERVICE_LISTENER);
    xpc_connection_set_event_handler(listener, ^(xpc_object_t peer) {
        if (xpc_get_type(peer) != XPC_TYPE_CONNECTION) return;
        xpc_connection_t p = (xpc_connection_t)peer;
        if (!peerAllowed(p)) {
            LOG("refused peer uid %u", xpc_connection_get_euid(p));
            xpc_connection_cancel(p);
            return;
        }
        __block bool started = false;
        xpc_connection_set_target_queue(p, gQ);
        xpc_connection_set_event_handler(p, ^(xpc_object_t msg) {
            if (xpc_get_type(msg) == XPC_TYPE_ERROR) {
                if (started) { started = false; doStop(); LOG("peer disconnected, stopped stream"); }
                return;
            }
            if (xpc_get_type(msg) != XPC_TYPE_DICTIONARY) return;
            xpc_object_t reply = xpc_dictionary_create_reply(msg);
            if (!reply) return;
            const char *cmd = xpc_dictionary_get_string(msg, "cmd");
            int64_t st = -2;
            if (cmd && strcmp(cmd, "start") == 0) {
                st = started ? 0 : doStart();
                if (st == 0) {
                    started = true;
                    xpc_dictionary_set_value(reply, "shm", xpc_shmem_create(gShm, gShmSize));
                    xpc_dictionary_set_uint64(reply, "size", gShmSize);
                }
            } else if (cmd && strcmp(cmd, "stop") == 0) {
                if (started) { started = false; doStop(); }
                st = 0;
            }
            xpc_dictionary_set_int64(reply, "status", st);
            xpc_connection_send_message(p, reply);
        });
        xpc_connection_resume(p);
    });
    xpc_connection_resume(listener);
    LOG("arldmicd ready (coreaudiod uid=%d)", (int)gAudioUid);
    dispatch_main();
    return 0;
}
