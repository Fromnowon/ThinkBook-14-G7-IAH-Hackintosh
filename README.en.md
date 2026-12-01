<h1 align="center">ThinkBook 14 G7+ IAH</h1>

<p align="center"><strong>macOS Tahoe 26.0 · Intel Core Ultra 9 285H · Arc 140T</strong></p>

<p align="center"><a href="README.md">简体中文</a>　/　<strong>English</strong></p>

<p align="center">
  <a href="#hardware-status">Hardware status</a> ·
  <a href="#sleep-measurements">Sleep measurements</a> ·
  <a href="#open-issues">Open issues</a> ·
  <a href="#next-steps">Next steps</a> ·
  <a href="https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/issues/1">Hardware discussion ↗</a>
</p>

This ThinkBook runs a **hardware-accelerated 3072 × 1920 desktop at 120 Hz** on its internal panel and enters S0ix low-power idle. OpenCore 1.0.8 boots from an external USB drive, preserving the factory Windows 11 boot setup on the internal drive. Current work focuses on desktop frame pacing and overnight battery drain with peripherals detached.

**Prebuilt kit for the 21TK**　Download `ThinkBook-21TK-Tahoe-25A354-v0.1.0.zip` from Releases. Run `Prepare-Windows.cmd` to generate the external-USB EFI, then run `Install.command` on Tahoe to install the prebuilt Arc 140T stack. [Download and checksum](https://github.com/Fromnowon/ThinkBook-14-G7-IAH-Hackintosh/releases/tag/v0.1.0-21tk-25A354) · [Install and recovery guide](release/START-HERE.md)

**Tested configuration · 2026-12-01**<br>
Model `21TK` · BIOS `R6CN24WW` · Tahoe build `25A354` · Tianma `TMA2061` internal eDP panel. All measurements below come from this machine.

![The ThinkBook’s internal display set to 120 Hz alongside the Tahoe 26.0 system information](assets/thinkbook-120hz.png)

*Captured on this ThinkBook on 2026-12-01. Displays shows the `TL145MDXP02` panel profile and a refresh rate of 120 Hz.*

**For other 21TK owners**　[OpenCore configuration, ACPI sources and networking patches](reference/README.md) · [120 Hz modeset logs](reference/evidence/display-120hz.txt) · [Clock-check patch](reference/patches/graphics/120hz-clock.patch)

## Hardware status

| Hardware | Verified behavior |
| :--- | :--- |
| **Arc 140T graphics** | XeGfx and XeMTL provide hardware compositing for WindowServer. The panel runs at 120 Hz over an uncompressed four-lane HBR3 link. |
| **S0ix sleep** | S0ix residency and GPU resume have been observed. Physical power-button wake can still fail on repeated tests. |
| **I219-V Ethernet** | The controller negotiates a gigabit link and its hardware can power down during sleep. |
| **BE200 wireless and Bluetooth** | Wi-Fi associates, obtains an IP address, enters D3hot during sleep and reconnects after wake. Onboard Bluetooth is enabled. |
| **Goodix trackpad** | The GXTP5100 uses GPIO interrupts. Both the I2C controller and the trackpad passed suspend and resume tests. |
| **Realtek audio** | The ALC257 passed audio testing with SimpleHDA and AppleALC using `layout-id=18`. |

<details>
<summary>Device IDs and the 120 Hz mode-setting fix</summary>

This is an Arrow Lake-H platform. The PCI IDs are `8086:7D51` for the Arc 140T, `8086:57A1` for the I219-V, and `8086:272B` for the BE200.

When the Tianma panel switched to 120 Hz, the actual pixel clock differed from the requested clock by just **1 kHz**. The driver's exact equality check consequently rejected a mode the hardware had already applied.

</details>

## Sleep measurements

| Test conditions | Measurement |
| :--- | :--- |
| **Short sleep on AC** · fully charged, peripherals attached | The external USB-C meter read **1.60–1.61 W**. Short sleep tests recorded about **99%** CPU package C10 residency and **91–93%** platform SLP_S0 residency. |
| **Overnight on battery** · USB hub, flash drive, USB Ethernet adapter and receiver attached | **92% → 83% in 7.35 hours**, averaging **1.22 percentage points per hour**. The machine returned to S0ix after each of five background wakes (DarkWakes). |

The overnight run ended in a forced restart. A subsequent EC-wake configuration passed one **61-second sleep**. On a later sleep with that same configuration, the power button, keyboard and lid all failed to wake the machine.

## Open issues

### An updating background reduces frame presentation on the 120 Hz desktop

System Settings stayed in front, the window positions were fixed, and the same small corner animation ran throughout. Changing only the test window underneath produced these whole-display presentation rates.

| Static background window | Continuously updating background window |
| :---: | :---: |
| **99.4–106.5 frames/s** | **47.5–50.6 frames/s** |

Finder reproduced the slowdown in the same layout. The trigger is reproducible. We are still measuring which compositing step costs the most time.

### Wake sources and peripherals

- **Lid wake.** The lid and the power button share an EC event. A separate lid-wake experiment triggered a false wake **17 ms** after sleep entry. Reliable power-button and lid wake remain under test.
- **Awaiting hardware validation.** Cold-start card access on the BayHub SD reader and userspace unlock with the ELAN fingerprint reader.

## Next steps

- [ ] **Repeat overnight sleep tests.** Keep OS and driver versions fixed and compare equal-duration battery runs with and without USB peripherals. Record charge, DarkWakes and SLP_S0 residency, then check that the power button restores the desktop the next morning.
- [ ] **Locate the compositing cost.** Alternate static and updating backgrounds in the layout above. Capture presentation intervals, draw calls per WindowServer submission, and time spent sampling and blurring the background.
- [ ] **Validate peripherals and document patches.** Test cold-start SD access and fingerprint unlock separately. Record upstream revisions, board-specific patches, test conditions and rollback steps for verified changes.

## Upstream projects

| Area | Projects and contributions |
| :--- | :--- |
| Graphics | The XeGfx driver, display and rendering patches, and framebuffer and Metal bring-up results from another ThinkBook. [WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx) · [ArrowWhatever](https://github.com/Mountainatic/ArrowWhatever) · [samwu07's ThinkBook 14+](https://github.com/samwu07/xegfx-thinkbook14plus-mtl) |
| Boot and sleep | [OpenCorePkg](https://github.com/acidanthera/OpenCorePkg) · [S0ixStandby](https://github.com/labrouss/S0ixStandby) |
| Networking | [IntelMausiEthernet](https://github.com/Mieze/IntelMausiEthernet) · [Eric-AirportItlwm](https://github.com/Ersiter/Eric-AirportItlwm) |
| Input and audio | [VoodooI2C](https://github.com/VoodooI2C/VoodooI2C) · [SimpleHDA](https://github.com/laobamac/SimpleHDA) · [AppleALC](https://github.com/acidanthera/AppleALC) |
