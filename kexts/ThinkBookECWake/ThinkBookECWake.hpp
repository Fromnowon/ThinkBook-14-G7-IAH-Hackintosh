#pragma once

#include <IOKit/IOService.h>
#include <stdint.h>

class IOACPIPlatformDevice;
class IOMemoryDescriptor;
class IOMemoryMap;
class IOPCIDevice;
class IOTimerEventSource;
class IOWorkLoop;

// ThinkBook 14 G7+ IAH（Arrow Lake-H / BIOS R6CN24WW）S0ix EC 唤醒与电源协同驱动 v1.2.2：
// 1. 绑定独立 DarkWake 载体设备 ECWK（TBEC0001, GPE 0x6E），在睡前智能等待并排空
//    CSST=1 后约 2.0 s 到达的 _Q47 过渡查询，醒后通过 25 ms EC 等待与 GPE 0x6E 有界轮询
//    捕获长睡后到达的 0x33/0x34（电源键按下/释放）与 0x15（开盖）查询并结合只读 ECMM 复核，
//    仅在真实人工唤醒时通过 requestUserActive() 点亮桌面，后台查询与 RTC 维护唤醒维持静默 DarkWake。
// 2. 在开机 +45 s 及每次睡醒 +10 s 为 Intel BE200（8086:272B）恢复被 AirportItlwm 清零的
//    PCIe ASPM L1（可通过 -nobe200aspm 关闭），降低桌面态 SoC Uncore 静态功耗约 0.4 W。
class ThinkBookECWake : public IOService {
    OSDeclareDefaultStructors(ThinkBookECWake)

public:
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    void free() override;

    IOReturn callPlatformFunction(const OSSymbol *functionName,
                                  bool waitForFunction,
                                  void *param1, void *param2,
                                  void *param3, void *param4) override;

private:
    static constexpr uint16_t kEcDataPort = 0x62;
    static constexpr uint16_t kEcCmdPort = 0x66;
    static constexpr uint8_t kEcObf = 0x01;
    static constexpr uint8_t kEcIbf = 0x02;
    static constexpr uint8_t kEcSciEvt = 0x20;
    static constexpr uint8_t kEcCmdQuery = 0x80;

    // ThinkBook 实机 FADT GPE0_BLK=0x1860 (len=32B), EC0._GPE=0x6E (bit 6 of byte 13)
    static constexpr uint16_t kGpe0Sts6ePort = 0x186D;
    static constexpr uint16_t kGpe0En6ePort = 0x187D;
    static constexpr uint8_t kGpe6eMask = 0x40;

    // DSDT EC0 ECMM 物理基址与关键唤醒/盖位字节偏移（只读映射）
    static constexpr uint64_t kEcmmPhysBase = 0xFE0B0400ULL;
    static constexpr uint32_t kEcmmLength = 0x100U;
    static constexpr uint32_t kEcmmWakOffset = 0xA4U;
    static constexpr uint8_t kWakPwrBtn = 0x01U;
    static constexpr uint8_t kWakLid = 0x04U;
    static constexpr uint8_t kWakKbd = 0x40U;
    static constexpr uint32_t kEcmmLidOffset = 0xB8U;
    static constexpr uint8_t kLidClosedMask = 0x02U;

    static constexpr uint32_t kSleepActionPriority = 40000U;
    static constexpr uint32_t kQuiesceActionPriority = 40000U;
    static constexpr uint32_t kWakeActionPriority = 20000U;
    static constexpr uint32_t kActiveActionPriority = 20000U;

    static constexpr uint32_t kMaxPreQueries = 32;
    static constexpr uint32_t kMaxWakeQueries = 16;

    // 长睡后 EC 脱离深睡响应可能超过 5 ms：醒后单次等待放宽至 25 ms，仅在 GPE 0x6E 触发时有界轮询
    static constexpr uint32_t kWakeEcIbfWaitUsec = 25000U;
    static constexpr uint32_t kWakePollStepUsec = 5000U;
    static constexpr uint32_t kWakePollStepMs = 5U;
    static constexpr uint32_t kWakePollMaxMsNoQuery = 120U;
    static constexpr uint32_t kWakePollTailMsAfterNonUser = 20U;

    // Intel BE200 Wi-Fi 7 (8086:272B) PCIe ASPM L1 延迟恢复参数
    static constexpr uint32_t kBe200VendorDevice = 0x272B8086U;
    static constexpr uint32_t kAspmBootDelayMs = 45000U;
    static constexpr uint32_t kAspmWakeDelayMs = 10000U;

    static void timerFired(OSObject *owner, IOTimerEventSource *sender);
    static void aspmTimerFired(OSObject *owner, IOTimerEventSource *sender);
    static uint8_t ioRead8(uint16_t port);
    static void ioWrite8(uint16_t port, uint8_t val);

    uint8_t readEcmm8(uint32_t offset) const;
    void findLidDevice();
    void applyBe200AspmL1();

    void drainEcQueries(uint32_t ibfWaitUsec,
                        uint8_t *outBuf,
                        uint32_t maxCount,
                        uint32_t *outCount,
                        bool *outTimedOut);
    void clearEcGpeStatus();
    void evaluateWakeSignals(bool *outHasUserWake);

    void onSleep();
    void onQuiesce();
    void onActive();
    void onWake();
    void publishTelemetry();
    void formatQueriesHex(const uint8_t *buf, uint32_t count, char *dst, size_t dstSize);

    IOACPIPlatformDevice *fAcpiDev{nullptr};
    IOACPIPlatformDevice *fLidDev{nullptr};
    IOMemoryDescriptor *fEcmmDesc{nullptr};
    IOMemoryMap *fEcmmMap{nullptr};
    const volatile uint8_t *fEcmmPtr{nullptr};

    IOWorkLoop *fWorkLoop{nullptr};
    IOTimerEventSource *fTimer{nullptr};
    IOTimerEventSource *fAspmTimer{nullptr};

    bool fBe200AspmEnabled{true};
    bool fBe200AspmApplied{false};
    uint32_t fBe200AspmApplyCount{0};
    uint16_t fBe200LnkCtlBefore{0};
    uint16_t fBe200LnkCtlAfter{0};

    bool fArmed{false};
    bool fNeedLidNotify{false};
    bool fLastWakePromoted{false};
    bool fWakeDeferredHit{false};
    uint8_t fPromoteStage{0};
    uint8_t fDeferredChecks{0};
    IOReturn fWakeCapRet{kIOReturnNotReady};

    uint32_t fCycleCount{0};
    uint32_t fLastSleepType{0};
    uint32_t fPreWaitMs{0};
    uint32_t fWakePollWaitMs{0};

    uint8_t fEcScBeforeSleep{0};
    uint8_t fEcScAfterSleepAction{0};
    uint8_t fEcScAtQuiesce{0};
    uint8_t fEcScAfterQuiesce{0};

    uint8_t fEcmmA4BeforeSleep{0};
    uint8_t fEcmmB8BeforeSleep{0};
    uint8_t fEcmmA4AtQuiesce{0};
    uint8_t fEcmmB8AtQuiesce{0};

    uint8_t fWakeEcSc{0};
    uint8_t fWakeGpe6d{0};
    uint8_t fWakeGpe7d{0};
    uint8_t fWakeEcmmA4{0};
    uint8_t fWakeEcmmB8{0};

    bool fPreTimedOut{false};
    bool fWakeTimedOut{false};

    uint32_t fPreSleepCount{0};
    uint32_t fQuiesceDrainedCount{0};
    uint32_t fWakeCount{0};

    const char *fLastUserWakeReason{"(none)"};
    uint8_t fPreSleepQueries[kMaxPreQueries]{};
    uint8_t fWakeQueries[kMaxWakeQueries]{};
    char fFmtBuf[192]{};
};
