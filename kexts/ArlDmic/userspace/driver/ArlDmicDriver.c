// ArlDmicDriver.c - CoreAudio AudioServerPlugIn（基于 OhMyDSP 架构适配 ThinkBook 14 G7+ IAH）
// 暴露原生系统输入设备 "Internal Microphone (DMIC)"（48 kHz, 2ch Float32），支持音量调节、静音与持久化。
#include <CoreAudio/AudioServerPlugIn.h>
#include <CoreFoundation/CoreFoundation.h>
#include <xpc/xpc.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <os/log.h>
#include <string.h>
#include <math.h>
#include "../protocol.h"

#define LOG(fmt, ...) os_log(OS_LOG_DEFAULT, "ArlDmic driver: " fmt, ##__VA_ARGS__)

enum { kObjPlugIn = kAudioObjectPlugInObject, kObjDevice = 2, kObjStream = 3, kObjVolume = 4, kObjMute = 5, kObjSource = 6 };
enum { kSourceID = 'imic' };
enum { kRate = 48000, kChannels = 2, kSafetyOffset = 960 };

// 增益区间 -6 .. +48 dB，默认 +30 dB（配合 3.84MHz OSR=80 + 双麦相干平均 + 110Hz高通/10kHz低通，底噪约 -60 dBFS 且说话不削波）
static const Float32 kDbMin = -6.0f, kDbMax = 48.0f, kDbDefault = 30.0f;
static Float32 gGainDb = 30.0f;
static volatile float gGainLin = 31.622776f;
static volatile UInt32 gMute = 0;

// 二阶 Butterworth 滤波器（110 Hz 高通去风扇/电流低频嗡鸣 + 10 kHz 低通去高频 PDM 量化沙沙声）
typedef struct { double b0, b1, b2, a1, a2, z1, z2; } Biquad;
static Biquad gHpf, gLpf;

static void biquadInitHpf(Biquad *q, double fc, double fs) {
    double w0 = 2.0 * M_PI * fc / fs;
    double cw = cos(w0), sw = sin(w0), alpha = sw / sqrt(2.0);
    double a0 = 1.0 + alpha;
    q->b0 = ((1.0 + cw) * 0.5) / a0;
    q->b1 = -(1.0 + cw) / a0;
    q->b2 = ((1.0 + cw) * 0.5) / a0;
    q->a1 = (-2.0 * cw) / a0;
    q->a2 = (1.0 - alpha) / a0;
    q->z1 = q->z2 = 0.0;
}
static void biquadInitLpf(Biquad *q, double fc, double fs) {
    double w0 = 2.0 * M_PI * fc / fs;
    double cw = cos(w0), sw = sin(w0), alpha = sw / sqrt(2.0);
    double a0 = 1.0 + alpha;
    q->b0 = ((1.0 - cw) * 0.5) / a0;
    q->b1 = (1.0 - cw) / a0;
    q->b2 = ((1.0 - cw) * 0.5) / a0;
    q->a1 = (-2.0 * cw) / a0;
    q->a2 = (1.0 - alpha) / a0;
    q->z1 = q->z2 = 0.0;
}
static inline float biquadStep(Biquad *q, float in) {
    double x = (double)in;
    double y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return (float)y;
}
static void setGainDb(Float32 db) {
    if (db < kDbMin) db = kDbMin;
    if (db > kDbMax) db = kDbMax;
    gGainDb = db;
    gGainLin = powf(10.0f, db / 20.0f);
}

static AudioServerPlugInHostRef gHost;
static pthread_mutex_t gLock = PTHREAD_MUTEX_INITIALIZER;
static UInt32 gIO;
static xpc_connection_t gConn;
static const volatile struct ArlDmicShm *gShm;
static const uint8_t *gRing;
static size_t gShmSize;
static uint32_t gRingFrames;

static bool linkStart(void) {
    gConn = xpc_connection_create_mach_service(ARLDMIC_MACH_SERVICE, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), 0);
    if (!gConn) return false;
    xpc_connection_set_event_handler(gConn, ^(xpc_object_t e) { (void)e; });
    xpc_connection_resume(gConn);
    xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(m, "cmd", "start");
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(gConn, m);
    bool ok = false;
    if (xpc_get_type(r) == XPC_TYPE_DICTIONARY && xpc_dictionary_get_int64(r, "status") == 0) {
        xpc_object_t sh = xpc_dictionary_get_value(r, "shm");
        void *region = NULL;
        size_t sz = sh ? xpc_shmem_map(sh, &region) : 0;
        if (sz >= ARLDMIC_SHM_HEADER && region) {
            const volatile struct ArlDmicShm *h = region;
            if (h->magic == ARLDMIC_SHM_MAGIC && h->channels == 2 && h->frameBytes == 8 && sz >= ARLDMIC_SHM_HEADER + h->ringBytes) {
                gShm = h;
                gRing = (const uint8_t *)region + ARLDMIC_SHM_HEADER;
                gShmSize = sz;
                gRingFrames = h->ringBytes / h->frameBytes;
                ok = true;
            }
        }
    } else if (xpc_get_type(r) == XPC_TYPE_ERROR) {
        LOG("daemon unreachable: %s", xpc_dictionary_get_string(r, XPC_ERROR_KEY_DESCRIPTION));
    } else {
        LOG("daemon start refused (status %lld)", (long long)xpc_dictionary_get_int64(r, "status"));
    }
    if (!ok) { xpc_connection_cancel(gConn); gConn = NULL; }
    return ok;
}

static void linkStop(void) {
    if (!gConn) return;
    xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_string(m, "cmd", "stop");
    xpc_object_t r = xpc_connection_send_message_with_reply_sync(gConn, m);
    (void)r;
    xpc_connection_cancel(gConn);
    gConn = NULL;
    if (gShm) {
        vm_deallocate(mach_task_self(), (vm_address_t)gShm, gShmSize);
        gShm = NULL;
        gRing = NULL;
    }
}

#define UNKNOWN kAudioHardwareUnknownPropertyError
typedef struct { UInt32 in; UInt32 *outSize; void *out; Boolean sizeOnly; UInt32 qSize; const void *qData; } Ctx;

static OSStatus putBytes(Ctx *c, const void *v, UInt32 n) {
    if (c->sizeOnly) { *c->outSize = n; return 0; }
    if (c->in < n) return kAudioHardwareBadPropertySizeError;
    memcpy(c->out, v, n);
    *c->outSize = n;
    return 0;
}
static OSStatus putU32(Ctx *c, UInt32 v) { return putBytes(c, &v, 4); }
static OSStatus putF64(Ctx *c, Float64 v) { return putBytes(c, &v, 8); }
static OSStatus putCF(Ctx *c, CFStringRef s) {
    if (!c->sizeOnly && c->in < sizeof s) return kAudioHardwareBadPropertySizeError;
    if (!c->sizeOnly) CFRetain(s);
    return putBytes(c, &s, sizeof s);
}
static OSStatus putIDs(Ctx *c, const UInt32 *ids, UInt32 n) {
    if (c->sizeOnly) { *c->outSize = n * 4; return 0; }
    UInt32 fit = c->in / 4;
    if (fit > n) fit = n;
    memcpy(c->out, ids, fit * 4);
    *c->outSize = fit * 4;
    return 0;
}
static AudioStreamBasicDescription fmt(void) {
    AudioStreamBasicDescription f = {0};
    f.mSampleRate = kRate;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    f.mBytesPerPacket = f.mBytesPerFrame = 4 * kChannels;
    f.mFramesPerPacket = 1;
    f.mChannelsPerFrame = kChannels;
    f.mBitsPerChannel = 32;
    return f;
}

static OSStatus getProp(AudioObjectID obj, const AudioObjectPropertyAddress *a, Ctx *c) {
    const AudioObjectPropertyScope scope = a->mScope;
    switch (obj) {
    case kObjPlugIn:
        switch (a->mSelector) {
        case kAudioObjectPropertyBaseClass: return putU32(c, kAudioObjectClassID);
        case kAudioObjectPropertyClass: return putU32(c, kAudioPlugInClassID);
        case kAudioObjectPropertyOwner: return putU32(c, kAudioObjectUnknown);
        case kAudioObjectPropertyManufacturer: return putCF(c, CFSTR("ThinkBook ArlDmic"));
        case kAudioObjectPropertyOwnedObjects: case kAudioPlugInPropertyDeviceList: { UInt32 id = kObjDevice; return putIDs(c, &id, 1); }
        case kAudioPlugInPropertyTranslateUIDToDevice: { UInt32 id = kObjDevice; return putU32(c, id); }
        case kAudioPlugInPropertyResourceBundle: return putCF(c, CFSTR(""));
        }
        return UNKNOWN;
    case kObjDevice:
        switch (a->mSelector) {
        case kAudioObjectPropertyBaseClass: return putU32(c, kAudioObjectClassID);
        case kAudioObjectPropertyClass: return putU32(c, kAudioDeviceClassID);
        case kAudioObjectPropertyOwner: return putU32(c, kObjPlugIn);
        case kAudioObjectPropertyName: return putCF(c, CFSTR("Internal Microphone (DMIC)"));
        case kAudioObjectPropertyManufacturer: return putCF(c, CFSTR("Intel ACE 1.5 SOF"));
        case kAudioObjectPropertyOwnedObjects: { UInt32 ids[4] = { kObjStream, kObjVolume, kObjMute, kObjSource }; return scope == kAudioObjectPropertyScopeOutput ? putIDs(c, ids, 0) : putIDs(c, ids, 4); }
        case kAudioDevicePropertyDeviceUID: return putCF(c, CFSTR("com.thinkbook.ArlDmic.InternalMicrophone"));
        case kAudioDevicePropertyModelUID: return putCF(c, CFSTR("com.thinkbook.ArlDmic.InternalMicrophone.model"));
        case kAudioDevicePropertyTransportType: return putU32(c, kAudioDeviceTransportTypeBuiltIn);
        case kAudioDevicePropertyRelatedDevices: { UInt32 id = kObjDevice; return putIDs(c, &id, 1); }
        case kAudioDevicePropertyClockDomain: return putU32(c, 0);
        case kAudioDevicePropertyDeviceIsAlive: return putU32(c, 1);
        case kAudioDevicePropertyDeviceIsRunning: return putU32(c, gIO > 0);
        case kAudioDevicePropertyDeviceCanBeDefaultDevice: return putU32(c, scope == kAudioObjectPropertyScopeOutput ? 0 : 1);
        case kAudioDevicePropertyDeviceCanBeDefaultSystemDevice: return putU32(c, scope == kAudioObjectPropertyScopeOutput ? 0 : 1);
        case kAudioDevicePropertyLatency: return putU32(c, 0);
        case kAudioDevicePropertyStreams: { UInt32 id = kObjStream; return scope == kAudioObjectPropertyScopeOutput ? putIDs(c, &id, 0) : putIDs(c, &id, 1); }
        case kAudioObjectPropertyControlList: { UInt32 ids[3] = { kObjVolume, kObjMute, kObjSource }; return scope == kAudioObjectPropertyScopeOutput ? putIDs(c, ids, 0) : putIDs(c, ids, 3); }
        case kAudioDevicePropertySafetyOffset: return putU32(c, scope == kAudioObjectPropertyScopeOutput ? 0 : kSafetyOffset);
        case kAudioDevicePropertyNominalSampleRate: return putF64(c, kRate);
        case kAudioDevicePropertyAvailableNominalSampleRates: { AudioValueRange r = { kRate, kRate }; return putBytes(c, &r, sizeof r); }
        case kAudioDevicePropertyIsHidden: return putU32(c, 0);
        case kAudioDevicePropertyZeroTimeStampPeriod: return putU32(c, gRingFrames ? gRingFrames : 16384);
        case kAudioDevicePropertyPreferredChannelsForStereo: { UInt32 ch[2] = { 1, 2 }; return putBytes(c, ch, sizeof ch); }
        }
        return UNKNOWN;
    case kObjStream:
        switch (a->mSelector) {
        case kAudioObjectPropertyBaseClass: return putU32(c, kAudioObjectClassID);
        case kAudioObjectPropertyClass: return putU32(c, kAudioStreamClassID);
        case kAudioObjectPropertyOwner: return putU32(c, kObjDevice);
        case kAudioObjectPropertyOwnedObjects: return putIDs(c, NULL, 0);
        case kAudioStreamPropertyIsActive: return putU32(c, 1);
        case kAudioStreamPropertyDirection: return putU32(c, 1);
        case kAudioStreamPropertyTerminalType: return putU32(c, kAudioStreamTerminalTypeMicrophone);
        case kAudioStreamPropertyStartingChannel: return putU32(c, 1);
        case kAudioStreamPropertyLatency: return putU32(c, 0);
        case kAudioStreamPropertyVirtualFormat: case kAudioStreamPropertyPhysicalFormat: { AudioStreamBasicDescription f = fmt(); return putBytes(c, &f, sizeof f); }
        case kAudioStreamPropertyAvailableVirtualFormats: case kAudioStreamPropertyAvailablePhysicalFormats: {
            AudioStreamRangedDescription r = { fmt(), { kRate, kRate } }; return putBytes(c, &r, sizeof r); }
        }
        return UNKNOWN;
    case kObjVolume: case kObjMute: case kObjSource:
        switch (a->mSelector) {
        case kAudioObjectPropertyBaseClass: return putU32(c, obj == kObjVolume ? kAudioLevelControlClassID : obj == kObjMute ? kAudioBooleanControlClassID : kAudioSelectorControlClassID);
        case kAudioObjectPropertyClass: return putU32(c, obj == kObjVolume ? kAudioVolumeControlClassID : obj == kObjMute ? kAudioMuteControlClassID : kAudioDataSourceControlClassID);
        case kAudioObjectPropertyOwner: return putU32(c, kObjDevice);
        case kAudioObjectPropertyOwnedObjects: return putIDs(c, NULL, 0);
        case kAudioControlPropertyScope: return putU32(c, kAudioObjectPropertyScopeInput);
        case kAudioControlPropertyElement: return putU32(c, kAudioObjectPropertyElementMain);
        }
        if (obj == kObjVolume) switch (a->mSelector) {
        case kAudioLevelControlPropertyScalarValue: { Float32 v = (gGainDb - kDbMin) / (kDbMax - kDbMin); return putBytes(c, &v, 4); }
        case kAudioLevelControlPropertyDecibelValue: return putBytes(c, &gGainDb, 4);
        case kAudioLevelControlPropertyDecibelRange: { AudioValueRange r = { kDbMin, kDbMax }; return putBytes(c, &r, sizeof r); }
        case kAudioLevelControlPropertyConvertScalarToDecibels: {
            if (c->sizeOnly) return putU32(c, 4); if (c->in < 4) return kAudioHardwareBadPropertySizeError;
            Float32 v = *(Float32 *)c->out; if (v < 0) v = 0; if (v > 1) v = 1; v = kDbMin + v * (kDbMax - kDbMin); return putBytes(c, &v, 4); }
        case kAudioLevelControlPropertyConvertDecibelsToScalar: {
            if (c->sizeOnly) return putU32(c, 4); if (c->in < 4) return kAudioHardwareBadPropertySizeError;
            Float32 v = *(Float32 *)c->out; if (v < kDbMin) v = kDbMin; if (v > kDbMax) v = kDbMax; v = (v - kDbMin) / (kDbMax - kDbMin); return putBytes(c, &v, 4); }
        }
        if (obj == kObjMute && a->mSelector == kAudioBooleanControlPropertyValue) return putU32(c, gMute);
        if (obj == kObjSource) switch (a->mSelector) {
        case kAudioSelectorControlPropertyCurrentItem: case kAudioSelectorControlPropertyAvailableItems: return putU32(c, kSourceID);
        case kAudioSelectorControlPropertyItemName: if (c->qSize >= 4 && *(const UInt32 *)c->qData == kSourceID) return putCF(c, CFSTR("Internal Microphone (DMIC)")); return kAudioHardwareIllegalOperationError;
        }
        return UNKNOWN;
    }
    return kAudioHardwareBadObjectError;
}

static Boolean isSettable(AudioObjectID o, const AudioObjectPropertyAddress *a) {
    return (o == kObjVolume && (a->mSelector == kAudioLevelControlPropertyScalarValue || a->mSelector == kAudioLevelControlPropertyDecibelValue)) ||
           (o == kObjMute && a->mSelector == kAudioBooleanControlPropertyValue) ||
           (o == kObjSource && a->mSelector == kAudioSelectorControlPropertyCurrentItem);
}

static void saveGain(void) {
    if (!gHost) return;
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberFloat32Type, &gGainDb);
    if (n) { gHost->WriteToStorage(gHost, CFSTR("gainDbV3"), n); CFRelease(n); }
}

static HRESULT QueryInterface(void *d, REFIID iid, LPVOID *out);
static ULONG AddRef(void *d) { (void)d; return 1; }
static ULONG Release(void *d) { (void)d; return 1; }
static OSStatus Initialize(AudioServerPlugInDriverRef d, AudioServerPlugInHostRef host) {
    (void)d; gHost = host;
    biquadInitHpf(&gHpf, 110.0, (double)kRate);
    biquadInitLpf(&gLpf, 10000.0, (double)kRate);
    setGainDb(kDbDefault);
    CFPropertyListRef v = NULL;
    if (host && host->CopyFromStorage(host, CFSTR("gainDbV3"), &v) == 0 && v) {
        Float32 g;
        if (CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue(v, kCFNumberFloat32Type, &g)) setGainDb(g);
        CFRelease(v);
    }
    LOG("initialized, input gain %.1f dB", gGainDb);
    return 0;
}
static OSStatus CreateDevice(AudioServerPlugInDriverRef d, CFDictionaryRef desc, const AudioServerPlugInClientInfo *ci, AudioObjectID *o) { (void)d; (void)desc; (void)ci; (void)o; return kAudioHardwareUnsupportedOperationError; }
static OSStatus DestroyDevice(AudioServerPlugInDriverRef d, AudioObjectID o) { (void)d; (void)o; return kAudioHardwareUnsupportedOperationError; }
static OSStatus AddDeviceClient(AudioServerPlugInDriverRef d, AudioObjectID o, const AudioServerPlugInClientInfo *ci) { (void)d; (void)o; (void)ci; return 0; }
static OSStatus RemoveDeviceClient(AudioServerPlugInDriverRef d, AudioObjectID o, const AudioServerPlugInClientInfo *ci) { (void)d; (void)o; (void)ci; return 0; }
static OSStatus PerformConfigChange(AudioServerPlugInDriverRef d, AudioObjectID o, UInt64 a, void *i) { (void)d; (void)o; (void)a; (void)i; return 0; }
static OSStatus AbortConfigChange(AudioServerPlugInDriverRef d, AudioObjectID o, UInt64 a, void *i) { (void)d; (void)o; (void)a; (void)i; return 0; }

static Boolean HasProperty(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t p, const AudioObjectPropertyAddress *a) {
    (void)d; (void)p; UInt32 sz = 0; Ctx c = { 0, &sz, NULL, true, 0, NULL }; return getProp(o, a, &c) == 0;
}
static OSStatus IsPropertySettable(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t p, const AudioObjectPropertyAddress *a, Boolean *s) {
    (void)d; (void)p; UInt32 sz = 0; Ctx c = { 0, &sz, NULL, true, 0, NULL }; OSStatus r = getProp(o, a, &c); *s = isSettable(o, a); return r;
}
static OSStatus GetPropertyDataSize(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t p, const AudioObjectPropertyAddress *a, UInt32 q, const void *qd, UInt32 *sz) {
    (void)d; (void)p; Ctx c = { 0, sz, NULL, true, q, qd }; return getProp(o, a, &c);
}
static OSStatus GetPropertyData(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t p, const AudioObjectPropertyAddress *a, UInt32 q, const void *qd, UInt32 in, UInt32 *out, void *data) {
    (void)d; (void)p; Ctx c = { in, out, data, false, q, qd }; return getProp(o, a, &c);
}
static OSStatus SetPropertyData(AudioServerPlugInDriverRef d, AudioObjectID o, pid_t p, const AudioObjectPropertyAddress *a, UInt32 q, const void *qd, UInt32 sz, const void *data) {
    (void)d; (void)p; (void)q; (void)qd;
    if (!isSettable(o, a)) return kAudioHardwareUnsupportedOperationError;
    if (sz != 4) return kAudioHardwareBadPropertySizeError;
    AudioObjectPropertyAddress ch[2]; UInt32 n = 0;
    if (o == kObjVolume) {
        Float32 v = *(const Float32 *)data;
        if (a->mSelector == kAudioLevelControlPropertyScalarValue) {
            if (v < 0) v = 0; if (v > 1) v = 1;
            setGainDb(kDbMin + v * (kDbMax - kDbMin));
        } else {
            setGainDb(v);
        }
        saveGain();
        ch[n++] = (AudioObjectPropertyAddress){ kAudioLevelControlPropertyScalarValue, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
        ch[n++] = (AudioObjectPropertyAddress){ kAudioLevelControlPropertyDecibelValue, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    } else if (o == kObjMute) {
        gMute = *(const UInt32 *)data ? 1 : 0;
        ch[n++] = (AudioObjectPropertyAddress){ kAudioBooleanControlPropertyValue, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
    } else if (*(const UInt32 *)data != kSourceID) {
        return kAudioHardwareIllegalOperationError;
    }
    if (n && gHost) gHost->PropertiesChanged(gHost, o, n, ch);
    return 0;
}

static OSStatus StartIO(AudioServerPlugInDriverRef d, AudioObjectID dev, UInt32 client) {
    (void)d; (void)client;
    if (dev != kObjDevice) return kAudioHardwareBadObjectError;
    OSStatus r = 0;
    pthread_mutex_lock(&gLock);
    if (gIO == 0) {
        gHpf.z1 = gHpf.z2 = 0.0;
        gLpf.z1 = gLpf.z2 = 0.0;
        if (!linkStart()) r = kAudioHardwareNotRunningError;
        else gIO = 1;
    } else {
        gIO++;
    }
    pthread_mutex_unlock(&gLock);
    LOG("StartIO -> %d (clients %u)", (int)r, (unsigned)gIO);
    return r;
}
static OSStatus StopIO(AudioServerPlugInDriverRef d, AudioObjectID dev, UInt32 client) {
    (void)d; (void)client;
    if (dev != kObjDevice) return kAudioHardwareBadObjectError;
    pthread_mutex_lock(&gLock);
    if (gIO > 0 && --gIO == 0) linkStop();
    pthread_mutex_unlock(&gLock);
    LOG("StopIO (clients %u)", (unsigned)gIO);
    return 0;
}

static OSStatus GetZeroTimeStamp(AudioServerPlugInDriverRef d, AudioObjectID dev, UInt32 client, Float64 *st, UInt64 *ht, UInt64 *seed) {
    (void)d; (void)dev; (void)client;
    const volatile struct ArlDmicShm *h = gShm;
    if (!h) return kAudioHardwareNotRunningError;
    uint32_t s1, s2, ep; uint64_t laps, t;
    do { s1 = h->seq; laps = h->laps; t = h->lapHostTime; ep = h->epoch; s2 = h->seq; } while ((s1 & 1) || s1 != s2);
    *st = (Float64)(laps * gRingFrames);
    *ht = t;
    *seed = (UInt64)ep + 1;
    return 0;
}

static OSStatus WillDoIOOperation(AudioServerPlugInDriverRef d, AudioObjectID dev, UInt32 client, UInt32 op, Boolean *will, Boolean *inPlace) {
    (void)d; (void)dev; (void)client;
    *will = (op == kAudioServerPlugInIOOperationReadInput);
    *inPlace = true;
    return 0;
}
static OSStatus BeginIOOperation(AudioServerPlugInDriverRef d, AudioObjectID dev, UInt32 client, UInt32 op, UInt32 n, const AudioServerPlugInIOCycleInfo *ci) {
    (void)d; (void)dev; (void)client; (void)op; (void)n; (void)ci; return 0;
}
static OSStatus EndIOOperation(AudioServerPlugInDriverRef d, AudioObjectID dev, UInt32 client, UInt32 op, UInt32 n, const AudioServerPlugInIOCycleInfo *ci) {
    (void)d; (void)dev; (void)client; (void)op; (void)n; (void)ci; return 0;
}

static inline float softLimit(float x) {
    if (x > 0.85f) return 0.85f + 0.15f * tanhf((x - 0.85f) / 0.15f);
    if (x < -0.85f) return -0.85f + 0.15f * tanhf((x + 0.85f) / 0.15f);
    return x;
}

static OSStatus DoIOOperation(AudioServerPlugInDriverRef d, AudioObjectID dev, AudioObjectID stream, UInt32 client, UInt32 op, UInt32 frames, const AudioServerPlugInIOCycleInfo *ci, void *buf, void *unused) {
    (void)d; (void)dev; (void)stream; (void)client; (void)unused;
    if (op != kAudioServerPlugInIOOperationReadInput) return 0;
    float *dst = (float *)buf;
    const volatile struct ArlDmicShm *h = gShm;
    if (!h || !gRing || gMute) { memset(dst, 0, frames * 8); return 0; }
    const int64_t first = (int64_t)ci->mInputTime.mSampleTime;
    const int64_t written = (int64_t)h->written;
    const int64_t rf = (int64_t)gRingFrames;
    const int32_t *ring = (const int32_t *)gRing;
    // 双麦相干阵列平均 0.5*(L+R) 降非相关底噪 3 dB，再经 110Hz HPF + 10kHz LPF + 软限幅
    const float k = 0.5f * gGainLin * (1.0f / 2147483648.0f);
    for (UInt32 i = 0; i < frames; i++) {
        int64_t s = first + i;
        float m = 0.0f;
        if (s >= 0 && s < written && s >= written - rf + 480) {
            int64_t idx = s % rf;
            float raw = ((float)ring[2 * idx] + (float)ring[2 * idx + 1]) * k;
            m = softLimit(biquadStep(&gLpf, biquadStep(&gHpf, raw)));
        }
        dst[2 * i]     = m;
        dst[2 * i + 1] = m;
    }
    return 0;
}

static AudioServerPlugInDriverInterface gIface = {
    NULL, QueryInterface, AddRef, Release, Initialize, CreateDevice, DestroyDevice, AddDeviceClient, RemoveDeviceClient,
    PerformConfigChange, AbortConfigChange, HasProperty, IsPropertySettable, GetPropertyDataSize, GetPropertyData, SetPropertyData,
    StartIO, StopIO, GetZeroTimeStamp, WillDoIOOperation, BeginIOOperation, DoIOOperation, EndIOOperation
};
static AudioServerPlugInDriverInterface *gIfacePtr = &gIface;
static AudioServerPlugInDriverRef gDriver = &gIfacePtr;

static HRESULT QueryInterface(void *d, REFIID iid, LPVOID *out) {
    (void)d;
    CFUUIDRef u = CFUUIDCreateFromUUIDBytes(NULL, iid);
    HRESULT r = E_NOINTERFACE;
    if (CFEqual(u, IUnknownUUID) || CFEqual(u, kAudioServerPlugInDriverInterfaceUUID)) { *out = gDriver; r = S_OK; }
    CFRelease(u);
    return r;
}

void *ArlDmicCreate(CFAllocatorRef alloc, CFUUIDRef type) {
    (void)alloc;
    return CFEqual(type, kAudioServerPlugInTypeUUID) ? gDriver : NULL;
}
