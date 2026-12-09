# ArlDmic v1.0.0

Lenovo ThinkBook 14 G7+ IAH（Arrow Lake-H `8086:7728` / Intel ACE 1.5 Audio DSP + Realtek ALC257）原生 macOS Tahoe 26.0 内建 PDM 阵列麦克风全双工驱动栈。

## 架构概览

1. **`ArlDmic.kext`**（内核伴生扩展，独立 `IOMatchCategory="ArlDmic"`）：
   - 与 `SimpleHDA + AppleALC` 零冲突共存；开机 `start()` 零寄存器写入，仅校验硬件并注册 `root` 专属 `IOUserClient`。
   - 负责 ACE 1.5 DSP 上下电、HDA Code Loader 固件加载、IPC4 Doorbell/Mailbox 通信、BDL/DMA 环形采集、以及全双工 `SD10` 解耦/链路 `PPLC[10]` 受控接口。
   - 支持 `-arldmicoff` 启动参数紧急禁用；`setPowerState(0)` 在 S0ix 睡眠前自动停流并彻底下电 DSP，确保零新增 S0ix 阻塞域。
2. **`arldmicd`**（`root` LaunchDaemon，`com.thinkbook.arldmicd`）：
   - 按需上电 DSP 并运行 SOF IPC4 Pipeline 0（`DMIC0 3.84 MHz / OSR=80 / 195-tap FIR -> HDA_HOST_IN` 48 kHz 2ch 32-bit）。
   - 内置**动态全双工扬声器桥接**（Pipeline 1：`HDA_HOST_OUT -> HDA_LINK_OUT -> PPLC[10]`）：当 DSP 处于激活态且检测到 `SimpleHDA/AppleHDA` 启动扬声器输出流 `SD10` 时，2 ms 内自动接管 `SD10` 至 `PPLC[10]` 直通发声，避免 ACE 1.5 Core 0 `SPA=1` 冻结传统耦合态 `SD10`；录音结束后自动复耦 `SD10` 并断电 DSP，异步刷新 `AppleHDAEngineOutput` 采样率至 48 kHz。
   - XPC 服务仅放行 `root (uid 0)` 与 `_coreaudiod`。
3. **`ArlDmic.driver`**（CoreAudio AudioServerPlugIn）：
   - 向 macOS 暴露原生输入设备 **`Internal Microphone (DMIC)`**（48 kHz 2ch）。
   - 执行双麦相干平均 `0.5 * (L + R)`、二阶 Butterworth `110 Hz` 高通 + `10 kHz` 低通滤波、默认 `+30.0 dB` 校准增益与软限幅（`softLimit`）。

## 编译与安装

```bash
# 1. 一键零警告编译全部 4 个目标（ArlDmic.kext / arldmicctl / arldmicd / ArlDmic.driver）
bash build.sh

# 2. 将 build/ArlDmic.kext 放入 OpenCore EFI/OC/Kexts/ 并在 config.plist 中启用（排在 SimpleHDA.kext 之后）

# 3. 下载并校验 Intel 官方签名 SOF IPC4 固件（上游 thesofproject/sof-bin v2026.09.2）
sudo bash fetch-firmware.sh

# 4. 安装用户态守护进程与 CoreAudio HAL 插件
sudo bash userspace/install.sh build
```

如需卸载用户态组件：

```bash
sudo bash userspace/install.sh uninstall
```
