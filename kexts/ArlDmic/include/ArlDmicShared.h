#ifndef ARL_DMIC_SHARED_H
#define ARL_DMIC_SHARED_H

#include <stdint.h>

#define ARL_DMIC_SERVICE_NAME "ArlDmic"
#define ARL_DMIC_MAX_STREAMS  30
#define ARL_DMIC_MAX_IPC_DATA 3840
#define ARL_DMIC_MAX_PATH     256

enum ArlDmicSelector : uint32_t {
    kArlDmicCmdDumpState    = 0,
    kArlDmicCmdReadNhlt     = 1,
    kArlDmicCmdBootDsp      = 2,
    kArlDmicCmdSendIpc4     = 3,
    kArlDmicCmdPollNotify   = 4,
    kArlDmicCmdCaptureStart = 5,
    kArlDmicCmdCaptureStat  = 6,
    kArlDmicCmdCaptureStop  = 7,
    kArlDmicCmdPowerDown    = 8,
    kArlDmicCmdBridgeCtl    = 9,
    kArlDmicCmdCount        = 10
};

struct ArlBridgeCtlReq {
    uint32_t stream_idx; // 输出流索引（iss .. iss+oss-1，例如 SD10）
    uint32_t decouple;   // 1 = PPCTL[stream_idx]=1 解耦，0 = 恢复原生耦合
    uint32_t link_run;   // 1 = 复位并启动 PPLC[stream_idx]，0 = 停止 PPLC[stream_idx]
    uint32_t tag;        // Stream Tag (1..15)
    uint32_t hda_fmt;    // HDA Format 字（如 0x0031 / 0x4031）
};

struct ArlStreamInfo {
    uint32_t ctl_sts;
    uint32_t lpib;
    uint32_t cbl;
    uint16_t lvi;
    uint16_t fmt;
    uint32_t bdll;
    uint32_t bdlu;
    uint32_t spib;
};

struct ArlStateDump {
    uint32_t real_vdid;
    uint32_t subsys;
    uint32_t class_rev;
    uint16_t pci_cmd;
    uint8_t  pm_state;
    uint8_t  bar_readable;
    uint32_t pgctl;
    uint32_t cgctl;

    uint64_t bar0_phys;
    uint64_t bar0_len;
    uint64_t bar4_phys;
    uint64_t bar4_len;

    uint16_t gcap;
    uint16_t wakests;
    uint32_t gctl;
    uint32_t intctl;
    uint32_t intsts;
    uint32_t llch;
    uint32_t pp_off;
    uint32_t ppctl;
    uint32_t ppsts;
    uint32_t spib_off;
    uint32_t spbfcctl;
    uint32_t ml_off;

    uint32_t stream_count;
    uint32_t iss;
    uint32_t oss;
    uint32_t bss;
    struct ArlStreamInfo streams[ARL_DMIC_MAX_STREAMS];

    uint32_t hfdsscs;
    uint32_t hfintipptr;
    uint32_t hfhipcie;
    uint32_t hfpwrctl;
    uint32_t hfpwrsts;
    uint16_t d0i3c;
    uint16_t high_regs_valid;
    uint32_t cxcap;
    uint32_t cxctl;
    uint32_t hfflgpxqwy;
    uint32_t hfflgpxqwy_err;
    uint32_t hipcidr;
    uint32_t hipcida;
    uint32_t hipctdr;
    uint32_t hipctda;
};

struct ArlBootReq {
    char     fw_path[ARL_DMIC_MAX_PATH];
    uint32_t payload_offset;   // 0 = 自动识别 $AE1/$CPD 偏移
    uint32_t cl_stream_idx;    // 空闲 Playback 流索引（>= iss）
    uint32_t cl_stream_tag;    // 非零且不与 AppleHDA 冲突的 stream tag (1..15)
    uint32_t enable_ipc_irq;   // 默认 0（纯轮询，不碰 Host MSI）
    uint32_t timeout_ms;       // 默认 2000
};

struct ArlBootResp {
    int32_t  status;           // 0 = 成功
    uint32_t failed_step;      // 定位失败阶段
    uint32_t fw_size;
    uint32_t payload_offset;
    uint32_t stripped_size;
    uint32_t hfdsscs;
    uint32_t hfpwrsts;
    uint32_t cxctl;
    uint32_t rom_sts;
    uint32_t rom_err;
    uint32_t sram_rom_sts;
    uint32_t sram_rom_err;
    uint32_t fw_ready_primary;
    uint32_t fw_ready_ext;
    uint32_t elapsed_ms;
    uint32_t cl_lpib;
};

struct ArlIpc4Req {
    uint32_t primary;
    uint32_t extension;
    uint32_t tx_size;
    uint32_t timeout_ms;
    uint8_t  tx_data[ARL_DMIC_MAX_IPC_DATA];
};

struct ArlIpc4Resp {
    int32_t  status;           // 0 = 收到回复, -60 = 超时
    uint32_t reply_primary;
    uint32_t reply_extension;
    uint32_t rx_size;
    uint32_t hipcida;
    uint32_t hipctdr;
    uint32_t rom_sts;
    uint32_t rom_err;
    uint8_t  rx_data[ARL_DMIC_MAX_IPC_DATA];
};

struct ArlCaptureStartReq {
    uint32_t stream_idx;       // 空闲 Input 流索引 (< iss)
    uint32_t stream_tag;       // stream tag (1..15)
    uint32_t hda_fmt;          // 例如 0x0041 (48kHz, 32-bit, 2ch) 或 0x0011 (48kHz, 16-bit, 2ch)
    uint32_t ring_bytes;       // 4KB 对齐，例如 131072 (128 KiB)
    uint32_t period_bytes;     // 例如 4096 或 8192
    uint32_t start_dma;        // 1 = 立刻置 RUN=1, 0 = 仅配置流和 BDL 等待 IPC4 启动后再 RUN
};

struct ArlCaptureStat {
    uint32_t active;
    uint32_t stream_idx;
    uint32_t stream_tag;
    uint32_t ring_bytes;
    uint32_t lpib;
    uint32_t sd_ctl_sts;
    uint32_t hfflgpxqwy;
    uint32_t hfflgpxqwy_err;
    uint64_t bdl_iova;
    uint32_t spk_sd_ctl;       // AppleHDA 主输出流 SD10 CTL/STS（零额外 IPC 轮询）
    uint32_t spk_sd_fmt;       // AppleHDA 主输出流 SD10 FMT
};

#endif
