# macOS Tahoe on the ThinkBook 14 G7+ IAH

[简体中文](README.md) · **English**

The Intel Arc 140T in this Lenovo ThinkBook 14 G7+ IAH drives an **accelerated 3072 × 1920 desktop at 120 Hz** on macOS Tahoe 26.0. The laptop also enters S0ix low-power idle. OpenCore 1.0.8 boots from an external USB drive, preserving the factory Windows 11 boot setup on the internal drive. This repository documents what works on this machine, how we measured it, and which problems we can reproduce. [Initial hardware report and discussion](https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/issues/1)

**Tested configuration (2026-12-01)** — Lenovo model `21TK`, BIOS `R6CN24WW`, Core Ultra 9 285H (Arrow Lake-H), Arc 140T (`8086:7D51`), Tianma `TMA2061` internal eDP panel, macOS 26.0 (build `25A354`). All measurements below come from this machine.

## Verified progress

| Component | Result |
| --- | --- |
| Graphics and internal display | XeGfx and XeMTL provide hardware compositing for WindowServer. The panel runs at 120 Hz over an uncompressed four-lane HBR3 link. During bring-up, the actual pixel clock differed from the requested clock by just 1 kHz. An exact equality check consequently rejected a mode the hardware had already applied. |
| Sleep and wake | The GPU suspends and resumes with the system. Short sleep tests recorded about 99% CPU package C10 residency and 91–93% platform SLP_S0 residency. Enabling the embedded controller's wake event allowed a short press of the physical power button to wake the machine. |
| Networking | The onboard I219-V (`8086:57A1`) negotiates gigabit Ethernet and its hardware can power down during sleep. The BE200 (`8086:272B`) joins Wi-Fi, obtains an IP address, enters D3hot during sleep and reconnects after wake. Onboard Bluetooth is enabled. |
| Trackpad and audio | The Goodix GXTP5100 uses GPIO interrupts. Both the I2C controller and the trackpad passed suspend and resume tests. Realtek ALC257 audio passed testing with SimpleHDA and AppleALC `layout-id=18`. |

### How sleep power was measured

| Test conditions | Measurement |
| --- | --- |
| Short sleep on AC, battery fully charged, peripherals attached | An external USB-C power meter read **1.60–1.61 W**. |
| Overnight on battery with a USB hub, flash drive, USB Ethernet adapter and receiver attached | The battery gauge fell **from 92% to 83% in 7.35 hours**, averaging **1.22 percentage points per hour**. The machine returned to S0ix after each of five background wakes (DarkWakes). This run preceded the power-button wake fix and required a forced restart at the end. |

## Open issues

- **An updating background can slow desktop compositing.** With System Settings in front, window positions fixed and the same small corner animation running, the display presented **99.4–106.5 frames/s** while the test window underneath was static. Updating that window continuously reduced the rate to **47.5–50.6 frames/s**. Finder reproduced the slowdown in the same layout. We can reproduce the trigger and are still identifying which rendering step costs the most time.
- **Overnight drain with peripherals detached and manual wake after a long sleep still need testing.** The power-button fix passed a 61-second sleep. A separate lid-wake test triggered a false wake 17 ms after sleep entry because the lid and power button share an embedded-controller event. The current configuration uses power-button wake.
- **Two peripherals still need hardware validation.** These are the BayHub SD card reader and a userspace unlock implementation for the ELAN fingerprint reader.

## Next steps

1. **Repeat the overnight sleep test.** Keep the OS and driver versions fixed and compare equal-duration battery runs with and without USB peripherals. Record starting and ending charge, background wake count and SLP_S0 residency. Check that the power button restores the desktop after a long sleep.
2. **Narrow down the frame-pacing cost.** Repeat the reproducible window layout, alternating between static and updating backgrounds. Capture display presentation intervals, draw calls per WindowServer submission, and time spent sampling and blurring the background.
3. **Test peripherals individually and document reproducible changes.** Test SD card access after a cold start and userspace fingerprint unlock separately. For verified changes, collect the upstream revisions, board-specific patches, test conditions and rollback procedures so other owners and upstream maintainers can review them.

## Upstream projects

The graphics work builds on XeGfx, the display and rendering patches from ArrowWhatever, and published ThinkBook framebuffer and Metal bring-up results. [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) · [ArrowWhatever](https://github.com/Mountainatic/ArrowWhatever) · [samwu07's ThinkBook 14+](https://github.com/samwu07/xegfx-thinkbook14plus-mtl)

OpenCore provides the bootloader and S0ixStandby supports low-power idle. Networking, input and audio draw on the drivers and debugging notes shared by these projects. [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) · [S0ixStandby](https://github.com/labrouss/S0ixStandby) · [IntelMausiEthernet](https://github.com/Mieze/IntelMausiEthernet) · [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm) · [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) · [SimpleHDA](https://github.com/laobamac/SimpleHDA) · [AppleALC](https://github.com/acidanthera/AppleALC)
