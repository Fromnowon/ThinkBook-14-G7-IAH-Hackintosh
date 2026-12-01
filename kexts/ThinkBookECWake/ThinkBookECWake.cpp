#include "ThinkBookECWake.hpp"

#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IORegistryEntry.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <IOKit/acpi/IOACPITypes.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/libkern.h>
#include <pexpert/pexpert.h>

#define super IOService
OSDefineMetaClassAndStructors(ThinkBookECWake, IOService)

uint8_t ThinkBookECWake::ioRead8(uint16_t port) {
    uint8_t val = 0;
    __asm__ volatile("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

void ThinkBookECWake::ioWrite8(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

uint8_t ThinkBookECWake::readEcmm8(uint32_t offset) const {
    if (!fEcmmPtr || offset >= kEcmmLength) {
        return 0;
    }
    return fEcmmPtr[offset];
}

void ThinkBookECWake::findLidDevice() {
    if (fLidDev) {
        return;
    }
    IORegistryIterator *it = IORegistryIterator::iterateOver(gIOACPIPlane, kIORegistryIterateRecursively);
    if (!it) {
        return;
    }
    while (OSObject *obj = it->getNextObject()) {
        IORegistryEntry *entry = OSDynamicCast(IORegistryEntry, obj);
        if (!entry) {
            continue;
        }
        const char *name = entry->getName(gIOACPIPlane);
        if (name && strcmp(name, "LID0") == 0) {
            if (IOACPIPlatformDevice *lid = OSDynamicCast(IOACPIPlatformDevice, entry)) {
                lid->retain();
                fLidDev = lid;
                break;
            }
        }
    }
    it->release();
}

bool ThinkBookECWake::start(IOService *provider) {
    if (!super::start(provider)) {
        return false;
    }

    fAcpiDev = OSDynamicCast(IOACPIPlatformDevice, provider);
    if (fAcpiDev) {
        fWakeCapRet = fAcpiDev->setSystemWakeCapabilityEnable(true);
    }

    // 只读无缓存映射 ECMM (0xFE0B0400, 256 B)，严禁写入
    fEcmmDesc = IOMemoryDescriptor::withPhysicalAddress(
        static_cast<IOPhysicalAddress>(kEcmmPhysBase), kEcmmLength, kIODirectionIn);
    if (fEcmmDesc) {
        fEcmmMap = fEcmmDesc->map(kIOMapInhibitCache);
        if (fEcmmMap) {
            fEcmmPtr = reinterpret_cast<const volatile uint8_t *>(fEcmmMap->getVirtualAddress());
        }
    }

    findLidDevice();

    uint32_t noAspmArg = 0;
    fBe200AspmEnabled = !PE_parse_boot_argn("-nobe200aspm", &noAspmArg, sizeof(noAspmArg));

    fWorkLoop = IOWorkLoop::workLoop();
    if (fWorkLoop) {
        fTimer = IOTimerEventSource::timerEventSource(this, &ThinkBookECWake::timerFired);
        if (fTimer) {
            if (fWorkLoop->addEventSource(fTimer) != kIOReturnSuccess) {
                fTimer->release();
                fTimer = nullptr;
            }
        }
        fAspmTimer = IOTimerEventSource::timerEventSource(this, &ThinkBookECWake::aspmTimerFired);
        if (fAspmTimer) {
            if (fWorkLoop->addEventSource(fAspmTimer) != kIOReturnSuccess) {
                fAspmTimer->release();
                fAspmTimer = nullptr;
            }
        }
    }

    // Sleep/Quiesce 设为 40000（晚于 S0ixStandby 的 32768），Wake/Active 设为 20000
    setProperty("IOPlatformSleepAction", static_cast<unsigned long long>(kSleepActionPriority), 32);
    setProperty("IOPlatformQuiesceAction", static_cast<unsigned long long>(kQuiesceActionPriority), 32);
    setProperty("IOPlatformWakeAction", static_cast<unsigned long long>(kWakeActionPriority), 32);
    setProperty("IOPlatformActiveAction", static_cast<unsigned long long>(kActiveActionPriority), 32);
    setProperty("Version", "1.2.2");
    setProperty("EcmmMapped", fEcmmPtr != nullptr);
    setProperty("LidFound", fLidDev != nullptr);
    setProperty("BE200AspmEnabled", fBe200AspmEnabled);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%x", static_cast<unsigned int>(fWakeCapRet));
    setProperty("WakeCapabilitySet", fFmtBuf);

    publishTelemetry();
    registerService();

    if (fBe200AspmEnabled && fAspmTimer) {
        fAspmTimer->setTimeoutMS(kAspmBootDelayMs);
    }

    IOLog("ThinkBookECWake: v1.2.2 started (wakeCap=0x%x ecmm=%d lid=%d be200Aspm=%d)\n",
          static_cast<unsigned int>(fWakeCapRet),
          fEcmmPtr != nullptr ? 1 : 0,
          fLidDev != nullptr ? 1 : 0,
          fBe200AspmEnabled ? 1 : 0);
    return true;
}

void ThinkBookECWake::stop(IOService *provider) {
    if (fWorkLoop && fAspmTimer) {
        fAspmTimer->cancelTimeout();
        fWorkLoop->removeEventSource(fAspmTimer);
    }
    if (fWorkLoop && fTimer) {
        fTimer->cancelTimeout();
        fWorkLoop->removeEventSource(fTimer);
    }
    super::stop(provider);
}

void ThinkBookECWake::free() {
    OSSafeReleaseNULL(fAspmTimer);
    OSSafeReleaseNULL(fTimer);
    OSSafeReleaseNULL(fWorkLoop);
    fEcmmPtr = nullptr;
    OSSafeReleaseNULL(fEcmmMap);
    OSSafeReleaseNULL(fEcmmDesc);
    OSSafeReleaseNULL(fLidDev);
    fAcpiDev = nullptr;
    super::free();
}

void ThinkBookECWake::aspmTimerFired(OSObject *owner, IOTimerEventSource *sender) {
    (void)sender;
    auto *self = OSDynamicCast(ThinkBookECWake, owner);
    if (!self) {
        return;
    }
    self->applyBe200AspmL1();
}

void ThinkBookECWake::applyBe200AspmL1() {
    if (!fBe200AspmEnabled) {
        return;
    }

    IORegistryIterator *it = IORegistryIterator::iterateOver(gIOServicePlane, kIORegistryIterateRecursively);
    if (!it) {
        return;
    }

    bool found = false;
    while (OSObject *obj = it->getNextObject()) {
        IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, obj);
        if (!pci) {
            continue;
        }
        uint32_t vidDid = pci->configRead32(kIOPCIConfigVendorID);
        if (vidDid != kBe200VendorDevice) {
            continue;
        }
        found = true;

        UInt8 pcieCap = 0;
        if (pci->findPCICapability(kIOPCIPCIExpressCapability, &pcieCap) == 0 || pcieCap == 0) {
            break;
        }
        uint32_t lnkCap = pci->configRead32(pcieCap + 0x0C);
        uint16_t lnkCtl = pci->configRead16(pcieCap + 0x10);
        fBe200LnkCtlBefore = lnkCtl;
        fBe200LnkCtlAfter = lnkCtl;

        // LNKCAP[11:10] bit1(0x2) 为 L1 支持位；仅当 ASPM[1:0] 被驱动清零时补写 L1 (0x2)
        if (((lnkCap >> 10) & 0x2U) != 0 && (lnkCtl & 0x3U) == 0) {
            uint16_t newCtl = static_cast<uint16_t>((lnkCtl & ~0x3U) | 0x2U);
            pci->configWrite16(pcieCap + 0x10, newCtl);
            uint16_t readBack = pci->configRead16(pcieCap + 0x10);
            fBe200LnkCtlAfter = readBack;
            fBe200AspmApplied = ((readBack & 0x3U) == 0x2U);
            if (fBe200AspmApplied) {
                ++fBe200AspmApplyCount;
            }
            IOLog("ThinkBookECWake: BE200 (%02x:%02x.%u) ASPM L1 applied (LNKCTL 0x%04x -> 0x%04x, count=%u)\n",
                  static_cast<unsigned int>(pci->getBusNumber()),
                  static_cast<unsigned int>(pci->getDeviceNumber()),
                  static_cast<unsigned int>(pci->getFunctionNumber()),
                  static_cast<unsigned int>(lnkCtl),
                  static_cast<unsigned int>(readBack),
                  static_cast<unsigned int>(fBe200AspmApplyCount));
        } else {
            fBe200AspmApplied = ((lnkCtl & 0x3U) == 0x2U || (lnkCtl & 0x3U) == 0x3U);
        }
        break;
    }
    it->release();

    if (found) {
        publishTelemetry();
    }
}

void ThinkBookECWake::timerFired(OSObject *owner, IOTimerEventSource *sender) {
    (void)sender;
    auto *self = OSDynamicCast(ThinkBookECWake, owner);
    if (!self) {
        return;
    }

    // ACPI 已恢复运行：此处严禁碰 0x62/0x66 EC 端口，仅通过只读 ECMM MMIO 复核延迟到达的唤醒位
    if (!self->fLastWakePromoted &&
        (self->fWakeGpe6d & kGpe6eMask) != 0 &&
        self->fDeferredChecks < 2U) {
        ++self->fDeferredChecks;
        bool hasUserWake = false;
        self->evaluateWakeSignals(&hasUserWake);
        if (hasUserWake) {
            self->fWakeDeferredHit = true;
        } else if (self->fDeferredChecks == 1U) {
            self->publishTelemetry();
            if (self->fTimer) {
                self->fTimer->setTimeoutMS(120);
            }
            return;
        }
    }

    if (self->fNeedLidNotify) {
        self->findLidDevice();
        if (self->fLidDev) {
            self->fNeedLidNotify = false;
            self->fLidDev->messageClients(
                kIOACPIMessageDeviceNotification,
                reinterpret_cast<void *>(static_cast<uintptr_t>(0x80)));
        }
    }

    if (self->fPromoteStage == 1) {
        if (IOPMrootDomain *pm = getPMRootDomain()) {
            pm->requestUserActive(self, self->fLastUserWakeReason);
        }
        self->fPromoteStage = 2;
        if (self->fTimer) {
            self->fTimer->setTimeoutMS(350);
        }
        return;
    }

    if (self->fPromoteStage == 2) {
        if (IOPMrootDomain *pm = getPMRootDomain()) {
            pm->requestUserActive(self, self->fLastUserWakeReason);
        }
        self->fPromoteStage = 0;
        self->publishTelemetry();
        return;
    }

    self->publishTelemetry();
}

void ThinkBookECWake::clearEcGpeStatus() {
    uint8_t sts = ioRead8(kGpe0Sts6ePort);
    uint8_t en = ioRead8(kGpe0En6ePort);
    if (sts == 0xFF && en == 0xFF) {
        return;
    }
    ioWrite8(kGpe0Sts6ePort, kGpe6eMask);
}

void ThinkBookECWake::drainEcQueries(uint32_t ibfWaitUsec,
                                     uint8_t *outBuf,
                                     uint32_t maxCount,
                                     uint32_t *outCount,
                                     bool *outTimedOut) {
    if (outTimedOut) {
        *outTimedOut = false;
    }

    const uint32_t maxSteps = (ibfWaitUsec / 10U > 0) ? (ibfWaitUsec / 10U) : 1U;

    for (uint32_t iter = 0; iter < maxCount; ++iter) {
        uint8_t sc = ioRead8(kEcCmdPort);
        if (sc == 0xFF) {
            break;
        }
        if ((sc & (kEcObf | kEcSciEvt)) == 0) {
            break;
        }

        if (sc & kEcObf) {
            (void)ioRead8(kEcDataPort);
            IODelay(50);
            continue;
        }

        uint32_t wait = 0;
        while ((ioRead8(kEcCmdPort) & kEcIbf) != 0 && wait < maxSteps) {
            IODelay(10);
            ++wait;
        }
        if (wait >= maxSteps) {
            if (outTimedOut) {
                *outTimedOut = true;
            }
            break;
        }

        ioWrite8(kEcCmdPort, kEcCmdQuery);

        wait = 0;
        while ((ioRead8(kEcCmdPort) & kEcObf) == 0 && wait < maxSteps) {
            IODelay(10);
            ++wait;
        }
        if (wait >= maxSteps) {
            if (outTimedOut) {
                *outTimedOut = true;
            }
            break;
        }

        uint8_t q = ioRead8(kEcDataPort);
        if (q != 0 && outBuf && outCount && *outCount < maxCount) {
            outBuf[(*outCount)++] = q;
        }
        IODelay(200);
    }
}

void ThinkBookECWake::onSleep() {
    uint32_t sleepType = 0;
    if (IOPMrootDomain *pm = getPMRootDomain()) {
        OSObject *prop = pm->copyProperty("IOPMSystemSleepType");
        if (OSNumber *num = OSDynamicCast(OSNumber, prop)) {
            sleepType = num->unsigned32BitValue();
        }
        OSSafeReleaseNULL(prop);
    }
    fLastSleepType = sleepType;

    if (sleepType != 7U) {
        fArmed = false;
        return;
    }

    if (fAspmTimer) {
        fAspmTimer->cancelTimeout();
    }

    fArmed = true;
    fNeedLidNotify = false;
    fLastWakePromoted = false;
    fWakeDeferredHit = false;
    fPromoteStage = 0;
    fDeferredChecks = 0;
    fLastUserWakeReason = "(none)";
    fPreWaitMs = 0;
    fWakePollWaitMs = 0;
    fPreSleepCount = 0;
    fQuiesceDrainedCount = 0;
    fWakeCount = 0;
    fPreTimedOut = false;
    fWakeTimedOut = false;
    for (uint32_t i = 0; i < kMaxPreQueries; ++i) {
        fPreSleepQueries[i] = 0;
    }
    for (uint32_t i = 0; i < kMaxWakeQueries; ++i) {
        fWakeQueries[i] = 0;
    }

    fEcScBeforeSleep = ioRead8(kEcCmdPort);
    fEcmmA4BeforeSleep = readEcmm8(kEcmmWakOffset);
    fEcmmB8BeforeSleep = readEcmm8(kEcmmLidOffset);

    // 先排空当前已有待处理项，再等待最多 2400 ms 捕获 CSST=1 后约 2.0 s 到达的 _Q47 过渡查询
    drainEcQueries(5000U, fPreSleepQueries, kMaxPreQueries, &fPreSleepCount, &fPreTimedOut);

    uint32_t quietAfterHit = 0;
    for (uint32_t step = 0; step < 96U; ++step) {
        IOSleep(25);
        fPreWaitMs += 25U;
        uint8_t sc = ioRead8(kEcCmdPort);
        if (sc != 0xFF && (sc & (kEcObf | kEcSciEvt)) != 0) {
            drainEcQueries(5000U, fPreSleepQueries, kMaxPreQueries, &fPreSleepCount, &fPreTimedOut);
            quietAfterHit = 0;
        } else if (fPreSleepCount > 0U) {
            ++quietAfterHit;
            if (quietAfterHit >= 4U) {
                break;
            }
        }
    }

    clearEcGpeStatus();
    fEcScAfterSleepAction = ioRead8(kEcCmdPort);
}

void ThinkBookECWake::onQuiesce() {
    // 关中断极短窗口：严禁 IOSleep / IOLog / 分配内存 / setProperty
    if (!fArmed) {
        return;
    }

    fEcmmA4AtQuiesce = readEcmm8(kEcmmWakOffset);
    fEcmmB8AtQuiesce = readEcmm8(kEcmmLidOffset);
    fEcScAtQuiesce = ioRead8(kEcCmdPort);
    uint32_t before = fPreSleepCount;
    bool qTimedOut = false;
    drainEcQueries(2000U, fPreSleepQueries, kMaxPreQueries, &fPreSleepCount, &qTimedOut);

    IODelay(1200);
    uint8_t sc = ioRead8(kEcCmdPort);
    if (sc != 0xFF && (sc & (kEcObf | kEcSciEvt)) != 0) {
        drainEcQueries(2000U, fPreSleepQueries, kMaxPreQueries, &fPreSleepCount, &qTimedOut);
    }
    if (qTimedOut) {
        fPreTimedOut = true;
    }

    fQuiesceDrainedCount = (fPreSleepCount >= before) ? (fPreSleepCount - before) : 0;
    clearEcGpeStatus();
    fEcScAfterQuiesce = ioRead8(kEcCmdPort);
}

void ThinkBookECWake::onActive() {
    if (!fArmed) {
        return;
    }
    fWakeEcSc = ioRead8(kEcCmdPort);
    fWakeGpe6d = ioRead8(kGpe0Sts6ePort);
    fWakeGpe7d = ioRead8(kGpe0En6ePort);
    fWakeEcmmA4 = readEcmm8(kEcmmWakOffset);
    fWakeEcmmB8 = readEcmm8(kEcmmLidOffset);
}

void ThinkBookECWake::evaluateWakeSignals(bool *outHasUserWake) {
    if (fEcmmPtr) {
        fWakeEcmmA4 = readEcmm8(kEcmmWakOffset);
        fWakeEcmmB8 = readEcmm8(kEcmmLidOffset);
    }

    // 实机深睡后按电源键时 Compal EC 可能上报 0x33（按下）或 0x34（释放/深睡唤醒）
    bool sawPwrBtn = false;
    bool saw15 = false;
    for (uint32_t i = 0; i < fWakeCount; ++i) {
        if (fWakeQueries[i] == 0x33U || fWakeQueries[i] == 0x34U) {
            sawPwrBtn = true;
        } else if (fWakeQueries[i] == 0x15U) {
            saw15 = true;
        }
    }

    uint8_t newWak = static_cast<uint8_t>(fWakeEcmmA4 & ~fEcmmA4AtQuiesce);
    bool lidOpen = (!fEcmmPtr) || ((fWakeEcmmB8 & kLidClosedMask) == 0);
    bool lidEdge = ((fWakeEcmmB8 ^ fEcmmB8AtQuiesce) & kLidClosedMask) != 0;

    fNeedLidNotify = saw15 || lidEdge || ((newWak & kWakLid) != 0);

    bool promoted = false;
    const char *reason = "(none)";
    if (sawPwrBtn || (newWak & kWakPwrBtn) != 0) {
        promoted = true;
        reason = "PowerButton";
    } else if (fNeedLidNotify && lidOpen) {
        promoted = true;
        reason = "LidOpen";
    } else if ((newWak & kWakKbd) != 0) {
        promoted = true;
        reason = "Keyboard";
    }

    if (promoted) {
        fLastWakePromoted = true;
        if (fPromoteStage == 0) {
            fPromoteStage = 1;
        }
        fLastUserWakeReason = reason;
    }
    if (outHasUserWake) {
        *outHasUserWake = promoted;
    }
}

void ThinkBookECWake::onWake() {
    if (!fArmed) {
        return;
    }
    fArmed = false;
    ++fCycleCount;

    fNeedLidNotify = false;
    fLastWakePromoted = false;
    fWakeDeferredHit = false;
    fPromoteStage = 0;
    fDeferredChecks = 0;
    fWakePollWaitMs = 0;
    fWakeTimedOut = false;
    fLastUserWakeReason = "(none)";

    const bool gpe6eFired = (fWakeGpe6d & kGpe6eMask) != 0;
    uint8_t sc = ioRead8(kEcCmdPort);
    if (gpe6eFired || (sc != 0xFF && (sc & (kEcObf | kEcSciEvt)) != 0)) {
        bool stepTimedOut = false;
        drainEcQueries(kWakeEcIbfWaitUsec, fWakeQueries, kMaxWakeQueries, &fWakeCount, &stepTimedOut);
        if (stepTimedOut) {
            fWakeTimedOut = true;
        }
    }

    bool hasUserWake = false;
    evaluateWakeSignals(&hasUserWake);

    // 仅在硬件确认 GPE 0x6E 触发（或 EC 端口短暂超时/未就绪）且尚未识别人工唤醒时执行有界轮询；
    // RTC / 网络维护 DarkWake（GPE 0x6E 未置位）零额外等待、零误促。
    if (!hasUserWake && (gpe6eFired || fWakeTimedOut || sc == 0xFF)) {
        uint32_t nonUserTailMs = 0;
        while (fWakePollWaitMs < kWakePollMaxMsNoQuery) {
            if (fWakeCount > 0U && nonUserTailMs >= kWakePollTailMsAfterNonUser) {
                break;
            }
            IODelay(kWakePollStepUsec);
            fWakePollWaitMs += kWakePollStepMs;

            uint32_t prevCount = fWakeCount;
            sc = ioRead8(kEcCmdPort);
            if (sc != 0xFF && (sc & (kEcObf | kEcSciEvt)) != 0) {
                bool stepTimedOut = false;
                drainEcQueries(kWakeEcIbfWaitUsec, fWakeQueries, kMaxWakeQueries, &fWakeCount, &stepTimedOut);
                if (stepTimedOut) {
                    fWakeTimedOut = true;
                }
            }
            evaluateWakeSignals(&hasUserWake);
            if (hasUserWake) {
                break;
            }
            if (fWakeCount > prevCount) {
                nonUserTailMs = 0;
            } else if (fWakeCount > 0U) {
                nonUserTailMs += kWakePollStepMs;
            }
        }
    }

    clearEcGpeStatus();

    if (fTimer) {
        fTimer->setTimeoutMS(80);
    }
    if (fBe200AspmEnabled && fAspmTimer) {
        fAspmTimer->setTimeoutMS(kAspmWakeDelayMs);
    }
}

IOReturn ThinkBookECWake::callPlatformFunction(const OSSymbol *functionName,
                                               bool waitForFunction,
                                               void *param1, void *param2,
                                               void *param3, void *param4) {
    if (functionName) {
        if (functionName->isEqualTo("IOPlatformSleepAction")) {
            onSleep();
            return kIOReturnSuccess;
        }
        if (functionName->isEqualTo("IOPlatformWakeAction")) {
            onWake();
            return kIOReturnSuccess;
        }
        if (functionName->isEqualTo("IOPlatformQuiesceAction")) {
            onQuiesce();
            return kIOReturnSuccess;
        }
        if (functionName->isEqualTo("IOPlatformActiveAction")) {
            onActive();
            return kIOReturnSuccess;
        }
    }
    return super::callPlatformFunction(functionName, waitForFunction, param1, param2, param3, param4);
}

void ThinkBookECWake::formatQueriesHex(const uint8_t *buf, uint32_t count, char *dst, size_t dstSize) {
    if (dstSize == 0) {
        return;
    }
    if (count == 0) {
        snprintf(dst, dstSize, "(none)");
        return;
    }
    size_t pos = 0;
    for (uint32_t i = 0; i < count && pos + 6 < dstSize; ++i) {
        int n = snprintf(dst + pos, dstSize - pos, "%s0x%02x", (i == 0) ? "" : " ", buf[i]);
        if (n <= 0) {
            break;
        }
        pos += static_cast<size_t>(n);
    }
}

void ThinkBookECWake::publishTelemetry() {
    setProperty("SleepCycleCount", static_cast<unsigned long long>(fCycleCount), 32);
    setProperty("LastSleepType", static_cast<unsigned long long>(fLastSleepType), 32);
    setProperty("LastPreWaitMs", static_cast<unsigned long long>(fPreWaitMs), 32);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fEcScBeforeSleep);
    setProperty("LastEcScBeforeDrain", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fEcScAfterSleepAction);
    setProperty("LastEcScAfterSleepAction", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fEcScAtQuiesce);
    setProperty("LastEcScAtQuiesce", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fEcScAfterQuiesce);
    setProperty("LastEcScAfterQuiesce", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fEcmmA4AtQuiesce);
    setProperty("LastEcmmA4AtQuiesce", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fEcmmB8AtQuiesce);
    setProperty("LastEcmmB8AtQuiesce", fFmtBuf);

    setProperty("LastPreSleepDrainedCount", static_cast<unsigned long long>(fPreSleepCount), 32);
    setProperty("LastQuiesceDrainedCount", static_cast<unsigned long long>(fQuiesceDrainedCount), 32);
    setProperty("LastPreSleepTimedOut", fPreTimedOut);

    formatQueriesHex(fPreSleepQueries, fPreSleepCount, fFmtBuf, sizeof(fFmtBuf));
    setProperty("LastPreSleepQueriesHex", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fWakeEcSc);
    setProperty("LastWakeEcSc", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fWakeGpe6d);
    setProperty("LastWakeGpe6d", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fWakeGpe7d);
    setProperty("LastWakeGpe7d", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fWakeEcmmA4);
    setProperty("LastWakeEcmmA4", fFmtBuf);

    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%02x", fWakeEcmmB8);
    setProperty("LastWakeEcmmB8", fFmtBuf);

    setProperty("LastWakeDrainedCount", static_cast<unsigned long long>(fWakeCount), 32);
    setProperty("LastWakePollWaitMs", static_cast<unsigned long long>(fWakePollWaitMs), 32);
    setProperty("LastWakeDeferredHit", fWakeDeferredHit);
    setProperty("LastWakeTimedOut", fWakeTimedOut);
    setProperty("LastWakePromoted", fLastWakePromoted);
    setProperty("LastUserWakeReason", fLastUserWakeReason);

    formatQueriesHex(fWakeQueries, fWakeCount, fFmtBuf, sizeof(fFmtBuf));
    setProperty("LastWakeQueriesHex", fFmtBuf);

    setProperty("BE200AspmEnabled", fBe200AspmEnabled);
    setProperty("BE200AspmApplied", fBe200AspmApplied);
    setProperty("BE200AspmApplyCount", static_cast<unsigned long long>(fBe200AspmApplyCount), 32);
    snprintf(fFmtBuf, sizeof(fFmtBuf), "0x%04x->0x%04x",
             static_cast<unsigned int>(fBe200LnkCtlBefore),
             static_cast<unsigned int>(fBe200LnkCtlAfter));
    setProperty("BE200LnkCtlHex", fFmtBuf);
}
