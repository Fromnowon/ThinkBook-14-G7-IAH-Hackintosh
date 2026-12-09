// ArlDmic.kext v1.0.0
// ThinkBook 14 G7+ IAH (Arrow Lake-H 8086:7728, ACE 1.5) 伴生 DMIC 驱动
// 安全准则：
//   1. 开机 start() 零写操作，仅验证真实硬件 ID 并注册 root 专属 UserClient。
//   2. 独立 IOMatchCategory="ArlDmic"，与 AppleHDAController 零抢占。
//   3. 绝不碰 AppleHDAController 正在使用的 Stream、CORB/RIRB 或 Host MSI 中断。
//   4. 支持 -arldmicoff 紧急开关与睡眠前自动停流下电保护 S0ix。

#include "../include/ArlDmicShared.h"

#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IODMACommand.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <libkern/c++/OSData.h>
#include <pexpert/pexpert.h>
#include <mach/kmod.h>
#include <sys/vnode.h>
#include <sys/fcntl.h>
#include <sys/uio.h>
#include <sys/kauth.h>
#include <sys/errno.h>

// ---- 硬件寄存器常量（参考 Linux sound/soc/sof/intel/mtl.h & hda.h）----
namespace hw {
static constexpr uint32_t BIT31 = 0x80000000u;

// HDA BAR0
static constexpr uint32_t HDA_GCAP    = 0x00;
static constexpr uint32_t HDA_GCTL    = 0x08;
static constexpr uint32_t HDA_WAKESTS = 0x0E;
static constexpr uint32_t HDA_LLCH    = 0x14;
static constexpr uint32_t HDA_INTCTL  = 0x20;
static constexpr uint32_t HDA_INTSTS  = 0x24;
static constexpr uint32_t SD_BASE     = 0x80;
static constexpr uint32_t SD_STRIDE   = 0x20;
static constexpr uint32_t SD_CTL      = 0x00;
static constexpr uint32_t SD_STS      = 0x03;
static constexpr uint32_t SD_LPIB     = 0x04;
static constexpr uint32_t SD_CBL      = 0x08;
static constexpr uint32_t SD_LVI      = 0x0C;
static constexpr uint32_t SD_FMT      = 0x12;
static constexpr uint32_t SD_BDLPL    = 0x18;
static constexpr uint32_t SD_BDLPU    = 0x1C;
static constexpr uint32_t SD_CTL_SRST = 0x01;
static constexpr uint32_t SD_CTL_RUN  = 0x02;
static constexpr uint32_t HDA_CL_FMT  = 0x0040;
static constexpr uint32_t PPCTL_GPROCEN = 1u << 30;

// ACE 1.5 BAR4
static constexpr uint32_t MTL_HFDSSCS                 = 0x1000;
static constexpr uint32_t MTL_HFDSSCS_SPA             = 1u << 16;
static constexpr uint32_t MTL_HFDSSCS_CPA             = 1u << 24;
static constexpr uint32_t MTL_HFINTIPPTR              = 0x1108;
static constexpr uint32_t MTL_HFHIPCIE                = 0x1140;
static constexpr uint32_t MTL_HFPWRCTL                = 0x1D18;
static constexpr uint32_t MTL_HFPWRCTL_WPDSPHPXPG     = 1u << 0;
static constexpr uint32_t MTL_HFPWRSTS                = 0x1D1C;
static constexpr uint32_t MTL_HFPWRSTS_DSPHPXPGS      = 1u << 0;
static constexpr uint32_t MTL_HDA_VS_D0I3C            = 0x1D4A;

static constexpr uint32_t MTL_DSP2CXCAP_PRIMARY_CORE  = 0x178D00;
static constexpr uint32_t MTL_DSP2CXCTL_PRIMARY_CORE  = 0x178D04;
static constexpr uint32_t MTL_CXCTL_SPA               = 1u << 0;
static constexpr uint32_t MTL_CXCTL_CPA               = 1u << 8;
static constexpr uint32_t MTL_CXCTL_OSEL_MASK         = 0x3u << 24;
static constexpr uint32_t MTL_CXCTL_OSEL_HOST         = 0x2u << 24;

static constexpr uint32_t MTL_HFFLGPXQWY              = 0x163200;
static constexpr uint32_t MTL_HFFLGPXQWY_ERR          = 0x163204;

static constexpr uint32_t MTL_HFIPCXTDR               = 0x73200;
static constexpr uint32_t MTL_HFIPCXTDA               = 0x73204;
static constexpr uint32_t MTL_HFIPCXIDR               = 0x73210;
static constexpr uint32_t MTL_HFIPCXIDA               = 0x73214;
static constexpr uint32_t MTL_HFIPCXTDDY              = 0x73300;
static constexpr uint32_t MTL_HFIPCXIDDY              = 0x73380;

static constexpr uint32_t MTL_ROM_STS                 = 0x180000;
static constexpr uint32_t MTL_ROM_ERR                 = 0x180004;
static constexpr uint32_t MTL_UPLINK_MBOX             = 0x181000;
static constexpr uint32_t MTL_DOWNLINK_MBOX           = 0x188000;

static constexpr uint32_t ROM_IPC_CONTROL             = 0x01000000u;
static constexpr uint32_t ROM_IPC_PURGE_FW            = 0x00004000u;
static constexpr uint32_t FSR_MASK                    = 0x00FFFFFFu;
static constexpr uint32_t FSR_INIT_DONE               = 0x01u;
static constexpr uint32_t FSR_FW_ENTERED              = 0x05u;
static constexpr uint32_t IPC4_MSG_DIR_MASK           = 1u << 29;
} // namespace hw

static inline uint32_t rd32(volatile uint8_t *b, uint32_t o) {
    return *(volatile uint32_t *)(b + o);
}
static inline uint16_t rd16(volatile uint8_t *b, uint32_t o) {
    return *(volatile uint16_t *)(b + o);
}
static inline void wr32(volatile uint8_t *b, uint32_t o, uint32_t v) {
    *(volatile uint32_t *)(b + o) = v;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}
static inline void wr16(volatile uint8_t *b, uint32_t o, uint16_t v) {
    *(volatile uint16_t *)(b + o) = v;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}
static inline void wr8(volatile uint8_t *b, uint32_t o, uint8_t v) {
    *(volatile uint8_t *)(b + o) = v;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

struct DmaBuf {
    IOBufferMemoryDescriptor *data = nullptr;
    IOBufferMemoryDescriptor *bdl  = nullptr;
    IODMACommand *dataCmd = nullptr;
    IODMACommand *bdlCmd  = nullptr;
    uint64_t bdlIova = 0;
    uint32_t bdlCount = 0;
    uint32_t totalBytes = 0;

    void releaseAll() {
        if (dataCmd) { dataCmd->clearMemoryDescriptor(); dataCmd->release(); dataCmd = nullptr; }
        if (bdlCmd)  { bdlCmd->clearMemoryDescriptor();  bdlCmd->release();  bdlCmd  = nullptr; }
        if (data)    { data->release(); data = nullptr; }
        if (bdl)     { bdl->release();  bdl  = nullptr; }
        bdlIova = 0;
        bdlCount = 0;
        totalBytes = 0;
    }
};

class ArlDmic : public IOService {
    OSDeclareDefaultStructors(ArlDmic)

public:
    IOService *probe(IOService *provider, SInt32 *score) override;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    IOReturn setPowerState(unsigned long powerStateOrdinal, IOService *whatDevice) override;

    IOReturn cmdDumpState(ArlStateDump *out);
    IOReturn cmdReadNhlt(void *outBuf, size_t *inOutSize);
    IOReturn cmdBootDsp(const ArlBootReq *req, ArlBootResp *resp);
    IOReturn cmdSendIpc4(const ArlIpc4Req *req, ArlIpc4Resp *resp);
    IOReturn cmdPollNotify(ArlIpc4Resp *resp);
    IOReturn cmdCaptureStart(const ArlCaptureStartReq *req, ArlCaptureStat *stat);
    IOReturn cmdCaptureStat(ArlCaptureStat *stat);
    IOReturn cmdCaptureStop();
    IOReturn cmdPowerDown();
    IOReturn cmdBridgeCtl(const ArlBridgeCtlReq *req);
    IOMemoryDescriptor *getCaptureRingMemory();

private:
    IOPCIDevice *pci = nullptr;
    IOLock *hwLock = nullptr;

    IOMemoryMap *map0 = nullptr;
    IOMemoryMap *map4 = nullptr;
    volatile uint8_t *b0 = nullptr;
    volatile uint8_t *b4 = nullptr;
    size_t len0 = 0;
    size_t len4 = 0;

    uint32_t ppOff = 0;
    uint32_t spibOff = 0;
    uint32_t mlOff = 0;
    uint32_t iss = 0;
    uint32_t oss = 0;
    uint32_t bss = 0;

    bool dspPoweredByUs = false;
    bool capActive = false;
    uint32_t capStreamIdx = 0;
    uint32_t capStreamTag = 0;
    DmaBuf capBuf;

    bool ensureMappedD0(uint16_t *cmdOut = nullptr, uint8_t *pmOut = nullptr);
    void unmapBars();
    void scanCapsLocked();
    bool allocDmaBuffer(DmaBuf &buf, uint32_t bytes, uint32_t periodBytes, bool below4g);
    bool resetStreamLocked(uint32_t streamIdx);
    void setSpibLocked(uint32_t streamIdx, bool enable, uint32_t size);
    bool powerDownDspLocked();
    void stopCaptureLocked();
    void ipcHostDoneLocked();
    bool loadFile(const char *path, uint32_t maxBytes, OSData **out);
};

class ArlDmicUserClient : public IOUserClient {
    OSDeclareDefaultStructors(ArlDmicUserClient)

public:
    bool initWithTask(task_t owningTask, void *securityID, UInt32 type) override;
    bool start(IOService *provider) override;
    IOReturn clientClose() override;
    IOReturn externalMethod(uint32_t selector, IOExternalMethodArguments *args,
                            IOExternalMethodDispatch *dispatch, OSObject *target, void *reference) override;
    IOReturn clientMemoryForType(UInt32 type, IOOptionBits *options, IOMemoryDescriptor **memory) override;

private:
    ArlDmic *driver = nullptr;
};

#define super IOService
OSDefineMetaClassAndStructors(ArlDmic, IOService)
#undef super

#define super IOUserClient
OSDefineMetaClassAndStructors(ArlDmicUserClient, IOUserClient)
#undef super

static IOPMPowerState kPowerStates[2] = {
    { 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 1, kIOPMPowerOn, kIOPMPowerOn, kIOPMPowerOn, 0, 0, 0, 0, 0, 0, 0, 0 }
};

IOService *ArlDmic::probe(IOService *provider, SInt32 *score) {
    if (PE_parse_boot_argn("-arldmicoff", nullptr, 0)) {
        return nullptr;
    }
    IOPCIDevice *p = OSDynamicCast(IOPCIDevice, provider);
    if (!p) return nullptr;
    uint32_t vdid = p->configRead32(0x00);
    if ((vdid & 0xFFFF) != 0x8086 || ((vdid >> 16) & 0xFFFF) != 0x7728) {
        return nullptr;
    }
    return IOService::probe(provider, score);
}

bool ArlDmic::start(IOService *provider) {
    if (!IOService::start(provider)) return false;
    pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci) return false;
    pci->retain();
    hwLock = IOLockAlloc();
    if (!hwLock) {
        pci->release();
        pci = nullptr;
        return false;
    }

    // 挂载到系统根电源域（仅监听系统睡眠事件以自动下电 DSP 保护 S0ix），绝不加入 HDEF 父节点 PM 树干扰 AppleHDAController
    PMinit();
    IOPMrootDomain *rootDomain = getPMRootDomain();
    if (rootDomain) {
        rootDomain->joinPMtree(this);
    }
    registerPowerDriver(this, kPowerStates, 2);

    IOLog("ArlDmic: v1.0.0 attached to %s (idle, zero interference with HDEF PM)\n", pci->getName());
    registerService();
    return true;
}

void ArlDmic::stop(IOService *provider) {
    if (hwLock) {
        IOLockLock(hwLock);
        stopCaptureLocked();
        if (dspPoweredByUs) {
            powerDownDspLocked();
        }
        unmapBars();
        IOLockUnlock(hwLock);
        IOLockFree(hwLock);
        hwLock = nullptr;
    }
    PMstop();
    if (pci) {
        pci->release();
        pci = nullptr;
    }
    IOService::stop(provider);
}

IOReturn ArlDmic::setPowerState(unsigned long powerStateOrdinal, IOService *) {
    if (powerStateOrdinal == 0 && hwLock) {
        IOLockLock(hwLock);
        if (capActive || dspPoweredByUs) {
            IOLog("ArlDmic: entering sleep - stopping capture and powering down ACE DSP\n");
            stopCaptureLocked();
            if (dspPoweredByUs) {
                powerDownDspLocked();
            }
            unmapBars();
        }
        IOLockUnlock(hwLock);
    }
    return kIOPMAckImplied;
}

void ArlDmic::unmapBars() {
    b0 = nullptr; len0 = 0;
    b4 = nullptr; len4 = 0;
    if (map0) { map0->release(); map0 = nullptr; }
    if (map4) { map4->release(); map4 = nullptr; }
}

bool ArlDmic::ensureMappedD0(uint16_t *cmdOut, uint8_t *pmOut) {
    if (!pci) return false;
    uint16_t cmd = pci->configRead16(0x04);
    uint8_t pm = 0xFF;
    uint8_t cap = pci->configRead8(0x34);
    for (int i = 0; i < 48 && cap >= 0x40; i++) {
        uint32_t hdr = pci->configRead32(cap);
        if ((hdr & 0xFF) == 0x01) {
            pm = (uint8_t)(pci->configRead16(cap + 4) & 0x3);
            break;
        }
        cap = (uint8_t)((hdr >> 8) & 0xFC);
    }
    if (cmdOut) *cmdOut = cmd;
    if (pmOut)  *pmOut  = pm;

    if (!(cmd & 0x02) || pm != 0) {
        return false;
    }

    if (!map0) {
        map0 = pci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
        if (map0) {
            b0 = (volatile uint8_t *)map0->getVirtualAddress();
            len0 = (size_t)map0->getLength();
        }
    }
    if (!map4) {
        map4 = pci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress4);
        if (map4) {
            b4 = (volatile uint8_t *)map4->getVirtualAddress();
            len4 = (size_t)map4->getLength();
        }
    }
    if (!b0 || !b4 || len0 < 0x1000 || len4 < 0x190000) {
        return false;
    }
    scanCapsLocked();
    return true;
}

void ArlDmic::scanCapsLocked() {
    if (!b0 || len0 < 0x1000) return;
    uint16_t gcap = rd16(b0, hw::HDA_GCAP);
    iss = (gcap >> 8) & 0xF;
    oss = (gcap >> 12) & 0xF;
    bss = (gcap >> 3) & 0x1F;
    ppOff = 0; spibOff = 0; mlOff = 0;
    uint32_t off = rd32(b0, hw::HDA_LLCH) & 0xFFFF;
    for (int i = 0; i < 16 && off >= 0x40 && (off & 3) == 0 && off + 12 <= len0; i++) {
        uint32_t hdr = rd32(b0, off);
        if (hdr == 0xFFFFFFFF) break;
        uint32_t id = (hdr >> 16) & 0xFFF;
        if (id == 2) mlOff = off;
        else if (id == 3) ppOff = off;
        else if (id == 4) spibOff = off;
        off = hdr & 0xFFFF;
    }
}

IOReturn ArlDmic::cmdDumpState(ArlStateDump *out) {
    if (!out) return kIOReturnBadArgument;
    memset(out, 0, sizeof(*out));
    IOLockLock(hwLock);

    out->real_vdid = pci->configRead32(0x00);
    out->subsys    = pci->configRead32(0x2C);
    out->class_rev = pci->configRead32(0x08);
    out->pgctl     = pci->configRead32(0x44);
    out->cgctl     = pci->configRead32(0x48);

    bool ok = ensureMappedD0(&out->pci_cmd, &out->pm_state);
    out->bar_readable = ok ? 1 : 0;
    if (ok) {
        out->bar0_phys = (uint64_t)map0->getPhysicalAddress();
        out->bar0_len  = (uint64_t)len0;
        out->bar4_phys = (uint64_t)map4->getPhysicalAddress();
        out->bar4_len  = (uint64_t)len4;

        out->gcap    = rd16(b0, hw::HDA_GCAP);
        out->wakests = rd16(b0, hw::HDA_WAKESTS);
        out->gctl    = rd32(b0, hw::HDA_GCTL);
        out->intctl  = rd32(b0, hw::HDA_INTCTL);
        out->intsts  = rd32(b0, hw::HDA_INTSTS);
        out->llch    = rd32(b0, hw::HDA_LLCH);
        out->pp_off  = ppOff;
        out->spib_off = spibOff;
        out->ml_off  = mlOff;
        if (ppOff) {
            out->ppctl = rd32(b0, ppOff + 4);
            out->ppsts = rd32(b0, ppOff + 8);
        }
        if (spibOff) {
            out->spbfcctl = rd32(b0, spibOff + 4);
        }

        out->iss = iss; out->oss = oss; out->bss = bss;
        uint32_t total = iss + oss + bss;
        if (total > ARL_DMIC_MAX_STREAMS) total = ARL_DMIC_MAX_STREAMS;
        out->stream_count = total;
        for (uint32_t i = 0; i < total; i++) {
            uint32_t o = hw::SD_BASE + hw::SD_STRIDE * i;
            if (o + 0x20 > len0) break;
            out->streams[i].ctl_sts = rd32(b0, o + hw::SD_CTL);
            out->streams[i].lpib    = rd32(b0, o + hw::SD_LPIB);
            out->streams[i].cbl     = rd32(b0, o + hw::SD_CBL);
            out->streams[i].lvi     = rd16(b0, o + hw::SD_LVI);
            out->streams[i].fmt     = rd16(b0, o + hw::SD_FMT);
            out->streams[i].bdll    = rd32(b0, o + hw::SD_BDLPL);
            out->streams[i].bdlu    = rd32(b0, o + hw::SD_BDLPU);
            if (spibOff && spibOff + 8 + 8 * i + 4 <= len0) {
                out->streams[i].spib = rd32(b0, spibOff + 8 + 8 * i);
            }
        }

        // BAR4 0x0..0x10000 永远可读
        out->hfdsscs    = rd32(b4, hw::MTL_HFDSSCS);
        out->hfintipptr = rd32(b4, hw::MTL_HFINTIPPTR);
        out->hfhipcie   = rd32(b4, hw::MTL_HFHIPCIE);
        out->hfpwrctl   = rd32(b4, hw::MTL_HFPWRCTL);
        out->hfpwrsts   = rd32(b4, hw::MTL_HFPWRSTS);
        out->d0i3c      = rd16(b4, hw::MTL_HDA_VS_D0I3C);

        bool subOn = (out->hfdsscs != 0xFFFFFFFF) && ((out->hfdsscs & hw::MTL_HFDSSCS_CPA) != 0);
        bool hpOn  = (out->hfpwrsts != 0xFFFFFFFF) && ((out->hfpwrsts & hw::MTL_HFPWRSTS_DSPHPXPGS) != 0);
        if (subOn && hpOn) {
            out->high_regs_valid = 1;
            out->cxcap          = rd32(b4, hw::MTL_DSP2CXCAP_PRIMARY_CORE);
            out->cxctl          = rd32(b4, hw::MTL_DSP2CXCTL_PRIMARY_CORE);
            out->hfflgpxqwy     = rd32(b4, hw::MTL_HFFLGPXQWY);
            out->hfflgpxqwy_err = rd32(b4, hw::MTL_HFFLGPXQWY_ERR);
            out->hipcidr        = rd32(b4, hw::MTL_HFIPCXIDR);
            out->hipcida        = rd32(b4, hw::MTL_HFIPCXIDA);
            out->hipctdr        = rd32(b4, hw::MTL_HFIPCXTDR);
            out->hipctda        = rd32(b4, hw::MTL_HFIPCXTDA);
        }
    }

    IOLockUnlock(hwLock);
    return kIOReturnSuccess;
}

IOReturn ArlDmic::cmdReadNhlt(void *outBuf, size_t *inOutSize) {
    if (!outBuf || !inOutSize || *inOutSize < 64) return kIOReturnBadArgument;
    OSObject *acpiObj = pci->getProperty("acpi-device");
    IOACPIPlatformDevice *acpi = OSDynamicCast(IOACPIPlatformDevice, acpiObj);
    if (!acpi) return kIOReturnNotFound;

    OSObject *nbu0Obj = nullptr;
    IOReturn kr = acpi->evaluateObject("NBU0", &nbu0Obj);
    if (kr != kIOReturnSuccess || !nbu0Obj) return kIOReturnNotFound;

    OSData *nbu0 = OSDynamicCast(OSData, nbu0Obj);
    if (!nbu0 || nbu0->getLength() < 0x30) {
        nbu0Obj->release();
        return kIOReturnInvalid;
    }
    const uint8_t *p = (const uint8_t *)nbu0->getBytesNoCopy();
    uint64_t nhaa = 0, nhll = 0;
    memcpy(&nhaa, p + 0x0E, sizeof(nhaa));
    memcpy(&nhll, p + 0x26, sizeof(nhll));
    nbu0Obj->release();

    if (nhaa == 0 || nhll < 37 || nhll > 65536) return kIOReturnBadArgument;
    if (nhll > *inOutSize) {
        *inOutSize = (size_t)nhll;
        return kIOReturnNoSpace;
    }

    IOMemoryDescriptor *md = IOMemoryDescriptor::withPhysicalAddress(
        (IOPhysicalAddress)nhaa, (IOByteCount)nhll, kIODirectionIn);
    if (!md) return kIOReturnNoMemory;
    IOMemoryMap *map = md->map();
    if (!map) {
        md->release();
        return kIOReturnVMError;
    }
    memcpy(outBuf, (const void *)map->getVirtualAddress(), (size_t)nhll);
    *inOutSize = (size_t)nhll;
    map->release();
    md->release();
    return kIOReturnSuccess;
}

bool ArlDmic::loadFile(const char *path, uint32_t maxBytes, OSData **out) {
    *out = nullptr;
    vfs_context_t ctx = vfs_context_current();
    vnode_t vp = nullptr;
    if (vnode_open(path, FREAD, 0, 0, &vp, ctx) != 0) return false;

    struct vnode_attr va;
    VATTR_INIT(&va);
    VATTR_WANTED(&va, va_data_size);
    if (vnode_getattr(vp, &va, ctx) != 0 || va.va_data_size == 0 || va.va_data_size > maxBytes) {
        vnode_close(vp, FREAD, ctx);
        return false;
    }
    uint32_t sz = (uint32_t)va.va_data_size;
    void *mem = IOMalloc(sz);
    if (!mem) {
        vnode_close(vp, FREAD, ctx);
        return false;
    }
    int resid = 0;
    int err = vn_rdwr(UIO_READ, vp, (caddr_t)mem, (int)sz, 0, UIO_SYSSPACE, IO_NODELOCKED,
                      vfs_context_ucred(ctx), &resid, vfs_context_proc(ctx));
    vnode_close(vp, FREAD, ctx);
    if (err == 0 && resid == 0) {
        *out = OSData::withBytes(mem, sz);
    }
    IOFree(mem, sz);
    return *out != nullptr;
}

bool ArlDmic::allocDmaBuffer(DmaBuf &buf, uint32_t bytes, uint32_t periodBytes, bool below4g) {
    buf.releaseAll();
    uint32_t allocSz = (bytes + 4095u) & ~4095u;
    uint64_t mask = below4g ? 0x00000000FFFFF000ULL : 0x0000FFFFFFFFF000ULL;
    uint8_t bits = below4g ? 32 : 64;

    buf.data = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task, kIODirectionInOut, allocSz, mask);
    buf.bdl  = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(kernel_task, kIODirectionInOut, 4096, 0x0000FFFFFFFFF000ULL);
    buf.dataCmd = IODMACommand::withSpecification(kIODMACommandOutputHost64, bits, 0, IODMACommand::kMapped, 0, 1);
    buf.bdlCmd  = IODMACommand::withSpecification(kIODMACommandOutputHost64, 64,   0, IODMACommand::kMapped, 0, 1);
    if (!buf.data || !buf.bdl || !buf.dataCmd || !buf.bdlCmd) { buf.releaseAll(); return false; }
    if (buf.dataCmd->setMemoryDescriptor(buf.data) != kIOReturnSuccess ||
        buf.bdlCmd->setMemoryDescriptor(buf.bdl)   != kIOReturnSuccess) {
        buf.releaseAll();
        return false;
    }

    uint32_t *bdl = (uint32_t *)buf.bdl->getBytesNoCopy();
    memset(bdl, 0, 4096);
    uint64_t off = 0;
    uint32_t nent = 0;
    while (off < bytes) {
        IODMACommand::Segment64 seg;
        uint32_t n = 1;
        uint64_t start = off;
        if (buf.dataCmd->gen64IOVMSegments(&off, &seg, &n) != kIOReturnSuccess || n != 1 || off == start) {
            buf.releaseAll();
            return false;
        }
        uint64_t left = seg.fLength;
        if (start + left > bytes) left = bytes - start;
        uint64_t addr = seg.fIOVMAddr;
        uint64_t cur = start;
        while (left > 0) {
            uint64_t take = left;
            if (periodBytes > 0) {
                uint64_t toBoundary = periodBytes - (cur % periodBytes);
                if (take > toBoundary) take = toBoundary;
            }
            if (nent >= 256) { buf.releaseAll(); return false; }
            bdl[nent * 4 + 0] = (uint32_t)(addr & 0xFFFFFFFFu);
            bdl[nent * 4 + 1] = (uint32_t)(addr >> 32);
            bdl[nent * 4 + 2] = (uint32_t)take;
            bdl[nent * 4 + 3] = 0; // IOC=0，纯轮询不产生 MSI 中断干扰 AppleHDA
            nent++;
            addr += take;
            cur  += take;
            left -= take;
        }
    }

    uint64_t bo = 0;
    IODMACommand::Segment64 bs;
    uint32_t bn = 1;
    if (buf.bdlCmd->gen64IOVMSegments(&bo, &bs, &bn) != kIOReturnSuccess || bn != 1) {
        buf.releaseAll();
        return false;
    }
    buf.bdlIova = bs.fIOVMAddr;
    buf.bdlCount = nent;
    buf.totalBytes = bytes;
    return nent >= 1;
}

bool ArlDmic::resetStreamLocked(uint32_t streamIdx) {
    uint32_t o = hw::SD_BASE + hw::SD_STRIDE * streamIdx;
    // 清除 RUN 并置 SRST
    wr32(b0, o + hw::SD_CTL, (rd32(b0, o + hw::SD_CTL) & ~hw::SD_CTL_RUN) | hw::SD_CTL_SRST);
    bool entered = false;
    for (int i = 0; i < 1000; i++) {
        if (rd32(b0, o + hw::SD_CTL) & hw::SD_CTL_SRST) { entered = true; break; }
        IODelay(10);
    }
    if (!entered) return false;
    // 清 SRST 并等待出复位
    wr32(b0, o + hw::SD_CTL, rd32(b0, o + hw::SD_CTL) & ~hw::SD_CTL_SRST);
    for (int i = 0; i < 1000; i++) {
        if (!(rd32(b0, o + hw::SD_CTL) & hw::SD_CTL_SRST)) {
            wr8(b0, o + hw::SD_STS, 0x1C);
            return true;
        }
        IODelay(10);
    }
    return false;
}

void ArlDmic::setSpibLocked(uint32_t streamIdx, bool enable, uint32_t size) {
    if (!spibOff) return;
    uint32_t mask = 1u << streamIdx;
    uint32_t spibReg = spibOff + 8 + 8 * streamIdx;
    if (!enable) wr32(b0, spibReg, 0);
    uint32_t ctl = rd32(b0, spibOff + 4);
    ctl = enable ? (ctl | mask) : (ctl & ~mask);
    wr32(b0, spibOff + 4, ctl);
    if (enable) wr32(b0, spibReg, size);
}

void ArlDmic::ipcHostDoneLocked() {
    // 严格按 Linux mtl_ipc_host_done()
    wr32(b4, hw::MTL_HFIPCXTDR, rd32(b4, hw::MTL_HFIPCXTDR) | hw::BIT31);
    wr32(b4, hw::MTL_HFIPCXTDA, rd32(b4, hw::MTL_HFIPCXTDA) & ~hw::BIT31);
}

bool ArlDmic::powerDownDspLocked() {
    if (!b4) return false;
    // 1. 关 Primary Core（仅当子系统与 HP 域开启时访问 0x178D04）
    uint32_t hfdsscs = rd32(b4, hw::MTL_HFDSSCS);
    uint32_t hfpwrsts = rd32(b4, hw::MTL_HFPWRSTS);
    if ((hfdsscs & hw::MTL_HFDSSCS_CPA) && (hfpwrsts & hw::MTL_HFPWRSTS_DSPHPXPGS)) {
        uint32_t cx = rd32(b4, hw::MTL_DSP2CXCTL_PRIMARY_CORE);
        if (cx != 0xFFFFFFFF && (cx & hw::MTL_CXCTL_CPA)) {
            wr32(b4, hw::MTL_DSP2CXCTL_PRIMARY_CORE, cx & ~hw::MTL_CXCTL_SPA);
            IOSleep(2);
            for (int i = 0; i < 500; i++) {
                if (!(rd32(b4, hw::MTL_DSP2CXCTL_PRIMARY_CORE) & hw::MTL_CXCTL_CPA)) break;
                IODelay(100);
            }
        }
    }
    // 2. 清 HFPWRCTL.WPDSPHPXPG
    wr32(b4, hw::MTL_HFPWRCTL, rd32(b4, hw::MTL_HFPWRCTL) & ~hw::MTL_HFPWRCTL_WPDSPHPXPG);
    IOSleep(2);
    // 3. 关 DSP 子系统 MTL_HFDSSCS.SPA
    wr32(b4, hw::MTL_HFDSSCS, rd32(b4, hw::MTL_HFDSSCS) & ~hw::MTL_HFDSSCS_SPA);
    IOSleep(2);
    bool down = false;
    for (int i = 0; i < 500; i++) {
        if (!(rd32(b4, hw::MTL_HFDSSCS) & hw::MTL_HFDSSCS_CPA)) { down = true; break; }
        IODelay(100);
    }
    // 4. 严禁清零 PPCTL.GPROCEN！Arrow Lake-H 开机原值即 0x40000000，清零会挂起 AppleHDAController 扬声器输出。
    //    若此前启用了全双工扬声器桥接（PPCTL[iss] / PPLC[iss]），一并停止链路流并恢复原生耦合态。
    if (b0 && ppOff && oss > 0) {
        uint32_t spkIdx = iss; // SD10
        uint32_t pplcOff = ppOff + 0x10 + (iss + oss + bss) * 0x10 + spkIdx * 0x10;
        if (pplcOff + 8 <= len0) {
            wr32(b0, pplcOff, 0);
        }
        wr32(b0, ppOff + 4, (rd32(b0, ppOff + 4) & ~(1u << spkIdx)) | hw::PPCTL_GPROCEN);
    }
    dspPoweredByUs = false;
    return down;
}

IOReturn ArlDmic::cmdBootDsp(const ArlBootReq *req, ArlBootResp *resp) {
    if (!req || !resp) return kIOReturnBadArgument;
    memset(resp, 0, sizeof(*resp));
    IOLockLock(hwLock);

    uint64_t t0 = 0, t1 = 0;
    clock_get_uptime(&t0);

    uint16_t cmd = 0; uint8_t pm = 0xFF;
    bool mapped = ensureMappedD0(&cmd, &pm);
    if (!mapped && pm != 0) {
        // 若 AppleHDAController 空闲把 00:1F.3 置入 D3hot，按需安全拉回 D0（不动其他寄存器）
        pci->setPowerState(kIOPCIDeviceOnState, pci);
        IOSleep(15);
        mapped = ensureMappedD0(&cmd, &pm);
    }
    if (!mapped) {
        resp->status = -ENXIO;
        resp->failed_step = 1;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }
    if (!ppOff || !spibOff) {
        resp->status = -ENODEV;
        resp->failed_step = 2;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }

    // 校验目标 Code Loader 流确为空闲 Playback 流（严禁触碰 AppleHDA 占用流）
    uint32_t sidx = req->cl_stream_idx;
    uint32_t stag = req->cl_stream_tag;
    if (sidx < iss || sidx >= iss + oss || stag < 1 || stag > 15) {
        resp->status = -EINVAL;
        resp->failed_step = 3;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }
    uint32_t sdOff = hw::SD_BASE + hw::SD_STRIDE * sidx;
    uint32_t curCtl = rd32(b0, sdOff + hw::SD_CTL);
    uint32_t curCbl = rd32(b0, sdOff + hw::SD_CBL);
    if ((curCtl & hw::SD_CTL_RUN) || ((curCtl >> 20) & 0xF) != 0 || curCbl != 0) {
        resp->status = -EBUSY;
        resp->failed_step = 4;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }

    // 1. 读取签名固件文件
    OSData *fwData = nullptr;
    if (!loadFile(req->fw_path, 4 * 1024 * 1024, &fwData)) {
        resp->status = -ENOENT;
        resp->failed_step = 5;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }
    const uint8_t *fwBytes = (const uint8_t *)fwData->getBytesNoCopy();
    uint32_t fwLen = fwData->getLength();
    uint32_t payOff = req->payload_offset;
    if (payOff == 0 && fwLen >= 8) {
        if (memcmp(fwBytes, "$AE1", 4) == 0 || memcmp(fwBytes, "XMan", 4) == 0) {
            memcpy(&payOff, fwBytes + 4, 4);
        }
    }
    if (payOff >= fwLen) {
        fwData->release();
        resp->status = -EINVAL;
        resp->failed_step = 6;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }
    uint32_t strippedLen = fwLen - payOff;
    resp->fw_size = fwLen;
    resp->payload_offset = payOff;
    resp->stripped_size = strippedLen;

    // 2. 分配 Code Loader DMA 缓冲并拷贝固件载荷
    DmaBuf clBuf;
    if (!allocDmaBuffer(clBuf, strippedLen, 0, false)) {
        fwData->release();
        resp->status = -ENOMEM;
        resp->failed_step = 7;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }
    memcpy(clBuf.data->getBytesNoCopy(), fwBytes + payOff, strippedLen);
    fwData->release();

    // 3. 使能 HDA Processing Pipe GPROCEN 并执行 mtl_dsp_pre_fw_run
    wr32(b0, ppOff + 4, rd32(b0, ppOff + 4) | hw::PPCTL_GPROCEN);
    if (rd32(b4, hw::MTL_HFDSSCS) & hw::MTL_HFDSSCS_CPA) {
        powerDownDspLocked();
        wr32(b0, ppOff + 4, rd32(b0, ppOff + 4) | hw::PPCTL_GPROCEN);
    }

    wr32(b4, hw::MTL_HFDSSCS, rd32(b4, hw::MTL_HFDSSCS) | hw::MTL_HFDSSCS_SPA);
    IOSleep(2);
    bool cpaOk = false;
    for (int i = 0; i < 500; i++) {
        resp->hfdsscs = rd32(b4, hw::MTL_HFDSSCS);
        if (resp->hfdsscs & hw::MTL_HFDSSCS_CPA) { cpaOk = true; break; }
        IODelay(100);
    }
    if (!cpaOk) {
        clBuf.releaseAll();
        resp->status = -ETIMEDOUT;
        resp->failed_step = 8;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }
    dspPoweredByUs = true;

    wr32(b4, hw::MTL_HFPWRCTL, rd32(b4, hw::MTL_HFPWRCTL) | hw::MTL_HFPWRCTL_WPDSPHPXPG);
    IOSleep(2);
    bool hpOk = false;
    for (int i = 0; i < 500; i++) {
        resp->hfpwrsts = rd32(b4, hw::MTL_HFPWRSTS);
        if (resp->hfpwrsts & hw::MTL_HFPWRSTS_DSPHPXPGS) { hpOk = true; break; }
        IODelay(100);
    }
    if (!hpOk) {
        powerDownDspLocked();
        clBuf.releaseAll();
        resp->status = -ETIMEDOUT;
        resp->failed_step = 9;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }

    // 4. 配置 Code Loader Playback Stream（不置 RUN，不置中断位）
    if (!resetStreamLocked(sidx)) {
        powerDownDspLocked();
        clBuf.releaseAll();
        resp->status = -EIO;
        resp->failed_step = 10;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }
    wr32(b0, ppOff + 4, rd32(b0, ppOff + 4) | (1u << sidx));
    wr16(b0, sdOff + hw::SD_FMT, hw::HDA_CL_FMT);
    wr32(b0, sdOff + hw::SD_CBL, strippedLen);
    wr16(b0, sdOff + hw::SD_LVI, (uint16_t)(clBuf.bdlCount - 1));
    wr32(b0, sdOff + hw::SD_BDLPL, (uint32_t)(clBuf.bdlIova & 0xFFFFFFFFu));
    wr32(b0, sdOff + hw::SD_BDLPU, (uint32_t)(clBuf.bdlIova >> 32));
    wr32(b0, sdOff + hw::SD_CTL, (stag << 20));
    setSpibLocked(sidx, true, strippedLen);

    // 5. mtl_dsp_cl_init: 发 ROM_CONTROL + PURGE_FW，再上电 Primary Core
    uint32_t ipcHdr = hw::BIT31 | hw::ROM_IPC_CONTROL | hw::ROM_IPC_PURGE_FW | ((stag - 1) << 9);
    wr32(b4, hw::MTL_HFIPCXIDR, ipcHdr);

    uint32_t cx = rd32(b4, hw::MTL_DSP2CXCTL_PRIMARY_CORE);
    cx = (cx & ~hw::MTL_CXCTL_OSEL_MASK) | hw::MTL_CXCTL_OSEL_HOST;
    wr32(b4, hw::MTL_DSP2CXCTL_PRIMARY_CORE, cx);
    wr32(b4, hw::MTL_DSP2CXCTL_PRIMARY_CORE, cx | hw::MTL_CXCTL_SPA);
    IOSleep(2);
    bool coreOk = false;
    for (int i = 0; i < 500; i++) {
        resp->cxctl = rd32(b4, hw::MTL_DSP2CXCTL_PRIMARY_CORE);
        if (resp->cxctl & hw::MTL_CXCTL_CPA) { coreOk = true; break; }
        IODelay(100);
    }
    if (!coreOk) {
        setSpibLocked(sidx, false, 0);
        wr32(b0, ppOff + 4, rd32(b0, ppOff + 4) & ~(1u << sidx));
        resetStreamLocked(sidx);
        powerDownDspLocked();
        clBuf.releaseAll();
        resp->status = -ETIMEDOUT;
        resp->failed_step = 11;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }

    // 6. 等待 ROM 回复 IPC DONE（HFIPCXIDA bit31）
    bool ipcDone = false;
    for (int i = 0; i < 5000; i++) {
        if (rd32(b4, hw::MTL_HFIPCXIDA) & hw::BIT31) {
            wr32(b4, hw::MTL_HFIPCXIDA, hw::BIT31);
            ipcDone = true;
            break;
        }
        IODelay(100);
    }
    if (!ipcDone) {
        resp->rom_sts = rd32(b4, hw::MTL_HFFLGPXQWY);
        resp->rom_err = rd32(b4, hw::MTL_HFFLGPXQWY_ERR);
        setSpibLocked(sidx, false, 0);
        wr32(b0, ppOff + 4, rd32(b0, ppOff + 4) & ~(1u << sidx));
        resetStreamLocked(sidx);
        powerDownDspLocked();
        clBuf.releaseAll();
        resp->status = -ETIMEDOUT;
        resp->failed_step = 12;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }

    // 7. 等待 ROM_INIT_DONE (HFFLGPXQWY & 0xFFFFFF == 1)
    bool initDone = false;
    for (int i = 0; i < 5000; i++) {
        resp->rom_sts = rd32(b4, hw::MTL_HFFLGPXQWY);
        if ((resp->rom_sts & hw::FSR_MASK) == hw::FSR_INIT_DONE) { initDone = true; break; }
        IODelay(100);
    }
    if (!initDone) {
        resp->rom_err = rd32(b4, hw::MTL_HFFLGPXQWY_ERR);
        resp->sram_rom_sts = rd32(b4, hw::MTL_ROM_STS);
        resp->sram_rom_err = rd32(b4, hw::MTL_ROM_ERR);
        setSpibLocked(sidx, false, 0);
        wr32(b0, ppOff + 4, rd32(b0, ppOff + 4) & ~(1u << sidx));
        resetStreamLocked(sidx);
        powerDownDspLocked();
        clBuf.releaseAll();
        resp->status = -ETIMEDOUT;
        resp->failed_step = 13;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }

    // 8. 启动 Code Loader DMA 传输固件并等待 FW_ENTERED (5)
    wr32(b0, sdOff + hw::SD_CTL, (stag << 20) | hw::SD_CTL_RUN);
    uint32_t timeoutMs = req->timeout_ms ? req->timeout_ms : 2000;
    bool fwEntered = false;
    for (uint32_t i = 0; i < timeoutMs * 10; i++) {
        resp->rom_sts = rd32(b4, hw::MTL_HFFLGPXQWY);
        if ((resp->rom_sts & hw::FSR_MASK) == hw::FSR_FW_ENTERED) { fwEntered = true; break; }
        IODelay(100);
    }
    resp->cl_lpib      = rd32(b0, sdOff + hw::SD_LPIB);
    resp->rom_err      = rd32(b4, hw::MTL_HFFLGPXQWY_ERR);
    resp->sram_rom_sts = rd32(b4, hw::MTL_ROM_STS);
    resp->sram_rom_err = rd32(b4, hw::MTL_ROM_ERR);

    // 停止并清理 Code Loader 流
    wr32(b0, sdOff + hw::SD_CTL, rd32(b0, sdOff + hw::SD_CTL) & ~hw::SD_CTL_RUN);
    IODelay(100);
    setSpibLocked(sidx, false, 0);
    wr32(b0, ppOff + 4, rd32(b0, ppOff + 4) & ~(1u << sidx));
    resetStreamLocked(sidx);
    clBuf.releaseAll();

    if (!fwEntered) {
        powerDownDspLocked();
        resp->status = -ETIMEDOUT;
        resp->failed_step = 14;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }

    // 9. 等待 DSP 发送 IPC4 FW_READY 通知（HFIPCXTDR bit31）
    bool gotReady = false;
    for (int i = 0; i < 10000; i++) {
        uint32_t tdr = rd32(b4, hw::MTL_HFIPCXTDR);
        if (tdr & hw::BIT31) {
            resp->fw_ready_primary = tdr & ~hw::BIT31;
            resp->fw_ready_ext = rd32(b4, hw::MTL_HFIPCXTDDY);
            ipcHostDoneLocked();
            gotReady = true;
            break;
        }
        IODelay(100);
    }

    clock_get_uptime(&t1);
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(t1 - t0, &ns);
    resp->elapsed_ms = (uint32_t)(ns / 1000000ULL);
    resp->status = gotReady ? 0 : -ETIMEDOUT;
    resp->failed_step = gotReady ? 0 : 15;

    IOLockUnlock(hwLock);
    return kIOReturnSuccess;
}

IOReturn ArlDmic::cmdSendIpc4(const ArlIpc4Req *req, ArlIpc4Resp *resp) {
    if (!req || !resp || req->tx_size > ARL_DMIC_MAX_IPC_DATA) return kIOReturnBadArgument;
    memset(resp, 0, sizeof(*resp));
    IOLockLock(hwLock);

    if (!ensureMappedD0() || !(rd32(b4, hw::MTL_HFDSSCS) & hw::MTL_HFDSSCS_CPA)) {
        resp->status = -ENXIO;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }

    // 等待发送通道空闲
    for (int i = 0; i < 2000; i++) {
        if (!(rd32(b4, hw::MTL_HFIPCXIDR) & hw::BIT31)) break;
        IODelay(50);
    }
    if (rd32(b4, hw::MTL_HFIPCXIDR) & hw::BIT31) {
        resp->status = -EBUSY;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }

    // 写入 Downlink Mailbox（按 32-bit 写入 MMIO）
    if (req->tx_size > 0) {
        uint32_t words = (req->tx_size + 3) / 4;
        for (uint32_t w = 0; w < words; w++) {
            uint32_t v = 0;
            uint32_t off = w * 4;
            uint32_t rem = req->tx_size - off;
            memcpy(&v, req->tx_data + off, rem >= 4 ? 4 : rem);
            wr32(b4, hw::MTL_DOWNLINK_MBOX + off, v);
        }
    }

    // 触发 IPC4 Host -> DSP
    wr32(b4, hw::MTL_HFIPCXIDDY, req->extension);
    wr32(b4, hw::MTL_HFIPCXIDR, (req->primary & ~hw::BIT31) | hw::BIT31);

    uint32_t timeoutMs = req->timeout_ms ? req->timeout_ms : 1000;
    bool gotReply = false;
    for (uint32_t i = 0; i < timeoutMs * 20; i++) {
        uint32_t ida = rd32(b4, hw::MTL_HFIPCXIDA);
        if (ida & hw::BIT31) {
            resp->hipcida = ida;
            wr32(b4, hw::MTL_HFIPCXIDA, hw::BIT31);
        }
        uint32_t tdr = rd32(b4, hw::MTL_HFIPCXTDR);
        if (tdr & hw::BIT31) {
            uint32_t prim = tdr & ~hw::BIT31;
            uint32_t ext  = rd32(b4, hw::MTL_HFIPCXTDDY);
            resp->hipctdr = tdr;
            if (prim & hw::IPC4_MSG_DIR_MASK) {
                resp->reply_primary = prim;
                resp->reply_extension = ext;
                // 拷贝 Uplink Mailbox 前 512B（若大配置返回可扩）
                uint32_t copyLen = 512;
                for (uint32_t off = 0; off < copyLen; off += 4) {
                    uint32_t v = rd32(b4, hw::MTL_UPLINK_MBOX + off);
                    memcpy(resp->rx_data + off, &v, 4);
                }
                resp->rx_size = copyLen;
                ipcHostDoneLocked();
                gotReply = true;
                break;
            } else {
                // 跳过异步通知并 ACK
                ipcHostDoneLocked();
            }
        }
        IODelay(50);
    }

    resp->rom_sts = rd32(b4, hw::MTL_HFFLGPXQWY);
    resp->rom_err = rd32(b4, hw::MTL_HFFLGPXQWY_ERR);
    resp->status = gotReply ? 0 : -ETIMEDOUT;
    IOLockUnlock(hwLock);
    return kIOReturnSuccess;
}

IOReturn ArlDmic::cmdPollNotify(ArlIpc4Resp *resp) {
    if (!resp) return kIOReturnBadArgument;
    memset(resp, 0, sizeof(*resp));
    IOLockLock(hwLock);
    if (!ensureMappedD0() || !(rd32(b4, hw::MTL_HFDSSCS) & hw::MTL_HFDSSCS_CPA)) {
        resp->status = -ENXIO;
        IOLockUnlock(hwLock);
        return kIOReturnSuccess;
    }
    uint32_t tdr = rd32(b4, hw::MTL_HFIPCXTDR);
    resp->hipctdr = tdr;
    resp->hipcida = rd32(b4, hw::MTL_HFIPCXIDA);
    resp->rom_sts = rd32(b4, hw::MTL_HFFLGPXQWY);
    resp->rom_err = rd32(b4, hw::MTL_HFFLGPXQWY_ERR);
    if (tdr & hw::BIT31) {
        resp->reply_primary = tdr & ~hw::BIT31;
        resp->reply_extension = rd32(b4, hw::MTL_HFIPCXTDDY);
        for (uint32_t off = 0; off < 256; off += 4) {
            uint32_t v = rd32(b4, hw::MTL_UPLINK_MBOX + off);
            memcpy(resp->rx_data + off, &v, 4);
        }
        resp->rx_size = 256;
        ipcHostDoneLocked();
        resp->status = 0;
    } else {
        resp->status = -EAGAIN;
    }
    IOLockUnlock(hwLock);
    return kIOReturnSuccess;
}

void ArlDmic::stopCaptureLocked() {
    if (capActive && b0) {
        uint32_t o = hw::SD_BASE + hw::SD_STRIDE * capStreamIdx;
        wr32(b0, o + hw::SD_CTL, rd32(b0, o + hw::SD_CTL) & ~hw::SD_CTL_RUN);
        IODelay(100);
        if (ppOff) {
            wr32(b0, ppOff + 4, rd32(b0, ppOff + 4) & ~(1u << capStreamIdx));
        }
        resetStreamLocked(capStreamIdx);
    }
    capActive = false;
    capBuf.releaseAll();
}

IOReturn ArlDmic::cmdCaptureStart(const ArlCaptureStartReq *req, ArlCaptureStat *stat) {
    if (!req || !stat) return kIOReturnBadArgument;
    memset(stat, 0, sizeof(*stat));
    IOLockLock(hwLock);

    if (!ensureMappedD0() || !ppOff) {
        IOLockUnlock(hwLock);
        return kIOReturnNotReady;
    }
    if (req->stream_idx >= iss || req->stream_tag < 1 || req->stream_tag > 15 ||
        req->ring_bytes < 4096 || req->ring_bytes > 1024 * 1024 || (req->ring_bytes & 0xFFF)) {
        IOLockUnlock(hwLock);
        return kIOReturnBadArgument;
    }

    stopCaptureLocked();

    uint32_t o = hw::SD_BASE + hw::SD_STRIDE * req->stream_idx;
    uint32_t curCtl = rd32(b0, o + hw::SD_CTL);
    uint32_t curCbl = rd32(b0, o + hw::SD_CBL);
    if ((curCtl & hw::SD_CTL_RUN) || ((curCtl >> 20) & 0xF) != 0 || curCbl != 0) {
        IOLockUnlock(hwLock);
        return kIOReturnBusy;
    }

    uint32_t period = req->period_bytes ? req->period_bytes : 4096;
    if (!allocDmaBuffer(capBuf, req->ring_bytes, period, true)) {
        IOLockUnlock(hwLock);
        return kIOReturnNoMemory;
    }
    memset(capBuf.data->getBytesNoCopy(), 0, req->ring_bytes);

    if (!resetStreamLocked(req->stream_idx)) {
        capBuf.releaseAll();
        IOLockUnlock(hwLock);
        return kIOReturnIOError;
    }

    wr32(b0, ppOff + 4, rd32(b0, ppOff + 4) | (1u << req->stream_idx));
    wr16(b0, o + hw::SD_FMT, (uint16_t)req->hda_fmt);
    wr32(b0, o + hw::SD_CBL, req->ring_bytes);
    wr16(b0, o + hw::SD_LVI, (uint16_t)(capBuf.bdlCount - 1));
    wr32(b0, o + hw::SD_BDLPL, (uint32_t)(capBuf.bdlIova & 0xFFFFFFFFu));
    wr32(b0, o + hw::SD_BDLPU, (uint32_t)(capBuf.bdlIova >> 32));
    uint32_t ctl = (req->stream_tag << 20) | (req->start_dma ? hw::SD_CTL_RUN : 0);
    wr32(b0, o + hw::SD_CTL, ctl);

    capActive = true;
    capStreamIdx = req->stream_idx;
    capStreamTag = req->stream_tag;

    stat->active = 1;
    stat->stream_idx = capStreamIdx;
    stat->stream_tag = capStreamTag;
    stat->ring_bytes = capBuf.totalBytes;
    stat->lpib = rd32(b0, o + hw::SD_LPIB);
    stat->sd_ctl_sts = rd32(b0, o + hw::SD_CTL);
    stat->bdl_iova = capBuf.bdlIova;
    if (oss > 0) {
        uint32_t spkOff = hw::SD_BASE + hw::SD_STRIDE * iss;
        if (spkOff + 0x20 <= len0) {
            stat->spk_sd_ctl = rd32(b0, spkOff + hw::SD_CTL);
            stat->spk_sd_fmt = rd16(b0, spkOff + hw::SD_FMT);
        }
    }
    if (rd32(b4, hw::MTL_HFDSSCS) & hw::MTL_HFDSSCS_CPA) {
        stat->hfflgpxqwy = rd32(b4, hw::MTL_HFFLGPXQWY);
        stat->hfflgpxqwy_err = rd32(b4, hw::MTL_HFFLGPXQWY_ERR);
    }

    IOLockUnlock(hwLock);
    return kIOReturnSuccess;
}

IOReturn ArlDmic::cmdCaptureStat(ArlCaptureStat *stat) {
    if (!stat) return kIOReturnBadArgument;
    memset(stat, 0, sizeof(*stat));
    IOLockLock(hwLock);
    if (capActive && b0) {
        uint32_t o = hw::SD_BASE + hw::SD_STRIDE * capStreamIdx;
        stat->active = 1;
        stat->stream_idx = capStreamIdx;
        stat->stream_tag = capStreamTag;
        stat->ring_bytes = capBuf.totalBytes;
        stat->lpib = rd32(b0, o + hw::SD_LPIB);
        stat->sd_ctl_sts = rd32(b0, o + hw::SD_CTL);
        stat->bdl_iova = capBuf.bdlIova;
        if (oss > 0) {
            uint32_t spkOff = hw::SD_BASE + hw::SD_STRIDE * iss;
            if (spkOff + 0x20 <= len0) {
                stat->spk_sd_ctl = rd32(b0, spkOff + hw::SD_CTL);
                stat->spk_sd_fmt = rd16(b0, spkOff + hw::SD_FMT);
            }
        }
        if (b4 && (rd32(b4, hw::MTL_HFDSSCS) & hw::MTL_HFDSSCS_CPA)) {
            stat->hfflgpxqwy = rd32(b4, hw::MTL_HFFLGPXQWY);
            stat->hfflgpxqwy_err = rd32(b4, hw::MTL_HFFLGPXQWY_ERR);
        }
    }
    IOLockUnlock(hwLock);
    return kIOReturnSuccess;
}

IOReturn ArlDmic::cmdCaptureStop() {
    IOLockLock(hwLock);
    stopCaptureLocked();
    IOLockUnlock(hwLock);
    return kIOReturnSuccess;
}

IOReturn ArlDmic::cmdPowerDown() {
    IOLockLock(hwLock);
    stopCaptureLocked();
    bool ok = true;
    if (ensureMappedD0()) {
        ok = powerDownDspLocked();
    }
    IOLockUnlock(hwLock);
    return ok ? kIOReturnSuccess : kIOReturnTimeout;
}

IOReturn ArlDmic::cmdBridgeCtl(const ArlBridgeCtlReq *req) {
    if (!req) return kIOReturnBadArgument;
    IOLockLock(hwLock);
    if (!ensureMappedD0() || !ppOff || oss == 0) {
        IOLockUnlock(hwLock);
        return kIOReturnNotReady;
    }
    if (req->stream_idx < iss || req->stream_idx >= iss + oss) {
        IOLockUnlock(hwLock);
        return kIOReturnBadArgument;
    }
    uint32_t total = iss + oss + bss;
    uint32_t pplcOff = ppOff + 0x10 + total * 0x10 + req->stream_idx * 0x10;
    if (pplcOff + 8 > len0) {
        IOLockUnlock(hwLock);
        return kIOReturnBadArgument;
    }

    if (!req->link_run) {
        wr32(b0, pplcOff, 0);
    }
    uint32_t ppctl = rd32(b0, ppOff + 4) | hw::PPCTL_GPROCEN;
    if (req->decouple) {
        ppctl |= (1u << req->stream_idx);
    } else {
        ppctl &= ~(1u << req->stream_idx);
    }
    wr32(b0, ppOff + 4, ppctl);

    if (req->decouple && req->link_run) {
        if (req->tag < 1 || req->tag > 15) {
            IOLockUnlock(hwLock);
            return kIOReturnBadArgument;
        }
        wr32(b0, pplcOff, 0x00000001u); // SRST=1
        IODelay(200);
        wr32(b0, pplcOff, 0x00000000u); // SRST=0
        IODelay(200);
        wr32(b0, pplcOff + 4, req->hda_fmt & 0xFFFFu);
        wr32(b0, pplcOff, (req->tag << 20) | 0x2u); // tag + RUN=1
    }

    IOLockUnlock(hwLock);
    return kIOReturnSuccess;
}

IOMemoryDescriptor *ArlDmic::getCaptureRingMemory() {
    IOMemoryDescriptor *ret = nullptr;
    IOLockLock(hwLock);
    if (capActive && capBuf.data) {
        ret = capBuf.data;
        ret->retain();
    }
    IOLockUnlock(hwLock);
    return ret;
}

// ---- ArlDmicUserClient（仅允许 root / administrator 连接）----

bool ArlDmicUserClient::initWithTask(task_t owningTask, void *securityID, UInt32 type) {
    if (clientHasPrivilege(owningTask, kIOClientPrivilegeAdministrator) != kIOReturnSuccess) {
        return false;
    }
    return IOUserClient::initWithTask(owningTask, securityID, type);
}

bool ArlDmicUserClient::start(IOService *provider) {
    if (!IOUserClient::start(provider)) return false;
    driver = OSDynamicCast(ArlDmic, provider);
    return driver != nullptr;
}

IOReturn ArlDmicUserClient::clientClose() {
    driver = nullptr;
    terminate();
    return kIOReturnSuccess;
}

IOReturn ArlDmicUserClient::clientMemoryForType(UInt32 type, IOOptionBits *options, IOMemoryDescriptor **memory) {
    if (!driver || type != 0 || !memory) return kIOReturnBadArgument;
    IOMemoryDescriptor *md = driver->getCaptureRingMemory();
    if (!md) return kIOReturnNotReady;
    *memory = md; // 调用方负责 release
    if (options) *options = kIOMapReadOnly;
    return kIOReturnSuccess;
}

IOReturn ArlDmicUserClient::externalMethod(uint32_t selector, IOExternalMethodArguments *args,
                                           IOExternalMethodDispatch *, OSObject *, void *) {
    if (!driver || !args) return kIOReturnNotAttached;
    switch (selector) {
    case kArlDmicCmdDumpState:
        if (!args->structureOutput || args->structureOutputSize < sizeof(ArlStateDump)) return kIOReturnBadArgument;
        args->structureOutputSize = sizeof(ArlStateDump);
        return driver->cmdDumpState((ArlStateDump *)args->structureOutput);

    case kArlDmicCmdReadNhlt: {
        if (!args->structureOutput || args->structureOutputSize < 64) return kIOReturnBadArgument;
        size_t sz = args->structureOutputSize;
        IOReturn r = driver->cmdReadNhlt(args->structureOutput, &sz);
        args->structureOutputSize = (uint32_t)sz;
        return r;
    }

    case kArlDmicCmdBootDsp:
        if (!args->structureInput || args->structureInputSize < sizeof(ArlBootReq) ||
            !args->structureOutput || args->structureOutputSize < sizeof(ArlBootResp)) return kIOReturnBadArgument;
        args->structureOutputSize = sizeof(ArlBootResp);
        return driver->cmdBootDsp((const ArlBootReq *)args->structureInput, (ArlBootResp *)args->structureOutput);

    case kArlDmicCmdSendIpc4:
        if (!args->structureInput || args->structureInputSize < sizeof(ArlIpc4Req) ||
            !args->structureOutput || args->structureOutputSize < sizeof(ArlIpc4Resp)) return kIOReturnBadArgument;
        args->structureOutputSize = sizeof(ArlIpc4Resp);
        return driver->cmdSendIpc4((const ArlIpc4Req *)args->structureInput, (ArlIpc4Resp *)args->structureOutput);

    case kArlDmicCmdPollNotify:
        if (!args->structureOutput || args->structureOutputSize < sizeof(ArlIpc4Resp)) return kIOReturnBadArgument;
        args->structureOutputSize = sizeof(ArlIpc4Resp);
        return driver->cmdPollNotify((ArlIpc4Resp *)args->structureOutput);

    case kArlDmicCmdCaptureStart:
        if (!args->structureInput || args->structureInputSize < sizeof(ArlCaptureStartReq) ||
            !args->structureOutput || args->structureOutputSize < sizeof(ArlCaptureStat)) return kIOReturnBadArgument;
        args->structureOutputSize = sizeof(ArlCaptureStat);
        return driver->cmdCaptureStart((const ArlCaptureStartReq *)args->structureInput,
                                       (ArlCaptureStat *)args->structureOutput);

    case kArlDmicCmdCaptureStat:
        if (!args->structureOutput || args->structureOutputSize < sizeof(ArlCaptureStat)) return kIOReturnBadArgument;
        args->structureOutputSize = sizeof(ArlCaptureStat);
        return driver->cmdCaptureStat((ArlCaptureStat *)args->structureOutput);

    case kArlDmicCmdCaptureStop:
        return driver->cmdCaptureStop();

    case kArlDmicCmdPowerDown:
        return driver->cmdPowerDown();

    case kArlDmicCmdBridgeCtl:
        if (!args->structureInput || args->structureInputSize < sizeof(ArlBridgeCtlReq)) return kIOReturnBadArgument;
        return driver->cmdBridgeCtl((const ArlBridgeCtlReq *)args->structureInput);

    default:
        return kIOReturnUnsupported;
    }
}

extern "C" {
extern kern_return_t _start(kmod_info_t *ki, void *data);
extern kern_return_t _stop(kmod_info_t *ki, void *data);
static kern_return_t arldmic_start(kmod_info_t *, void *) { return KERN_SUCCESS; }
static kern_return_t arldmic_stop(kmod_info_t *, void *) { return KERN_SUCCESS; }
__attribute__((visibility("default"))) KMOD_EXPLICIT_DECL(com.thinkbook.ArlDmic, "1.0.0", _start, _stop)
__attribute__((visibility("hidden"))) kmod_start_func_t *_realmain = arldmic_start;
__attribute__((visibility("hidden"))) kmod_stop_func_t *_antimain = arldmic_stop;
__attribute__((visibility("hidden"))) int _kext_apple_cc = __APPLE_CC__;
}
