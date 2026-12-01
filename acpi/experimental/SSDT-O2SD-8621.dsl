/*
 * SSDT-O2SD-8621: BayHub / O2 Micro 1217:8621 (SEABIRD1) SD 读卡器冷启动初始化
 *
 * 严格移植自 Linux 主线内核 drivers/mmc/host/sdhci-pci-o2micro.c (sdhci_pci_o2_probe
 * 中 PCI_DEVICE_ID_O2_SEABIRD1 分支) 至本机 ThinkBook 14 G7+ IAH 路径 \_SB.PC00.RP02.PXSX。
 * 仅在 Darwin (macOS) 下执行，不影响 Windows 11。
 */
DefinitionBlock ("", "SSDT", 2, "TB14", "O2SD8621", 0x00001000)
{
    External (_SB_.PC00.RP02.PXSX, DeviceObj)

    Scope (\_SB.PC00.RP02.PXSX)
    {
        OperationRegion (PCIC, PCI_Config, Zero, 0x0400)

        Field (PCIC, ByteAcc, NoLock, Preserve)
        {
            Offset (0xD3),
            LKWP,   8,          // O2_SD_LOCK_WP (0xD3)
            Offset (0x300),
            TUNC,   8           // O2_SD_TUNING_CTRL (0x300)
        }

        Field (PCIC, DWordAcc, NoLock, Preserve)
        {
            Offset (0xF0),
            MC2_,   32,         // O2_SD_MISC_CTRL2 (0xF0)
            Offset (0x304),
            PLLS,   32,         // O2_SD_PLL_SETTING (0x304)
            Offset (0x324),
            DETS,   32,         // O2_SD_DETECT_SETTING (0x324)
            Offset (0x3E4),
            FRG4,   32          // O2_SD_FUNC_REG4 (0x3E4)
        }

        Method (_INI, 0, NotSerialized)
        {
            If (_OSI ("Darwin"))
            {
                // 1. 解锁写保护 (O2_SD_LOCK_WP bit 7 = 0)
                And (LKWP, 0x7F, LKWP)

                // 2. 设置 SEABIRD1 PLL 与 FUNC_REG4 时钟使能位
                Store (PLLS, Local0)
                If (LEqual (And (Local0, 0xFF000000), 0x01000000))
                {
                    And (Local0, 0x0000FFFF, Local0)
                    Or (Local0, 0x1F340000, PLLS)
                }
                Else
                {
                    And (Local0, 0x0000FFFF, Local0)
                    Or (Local0, 0x25100000, PLLS)
                    Or (FRG4, 0x00400000, FRG4)
                }

                // 3. 设置 Tuning Windows = 5 (0x55)
                Store (0x55, TUNC)

                // 4. 调整 1st/2nd CD 防抖时间并启用卡检测
                And (MC2_, 0xFFE7FFFF, Local1)
                Or (Local1, 0x00180000, MC2_)
                Store (One, DETS)

                // 5. 重新加锁写保护 (O2_SD_LOCK_WP bit 7 = 1)
                Or (LKWP, 0x80, LKWP)
            }
        }
    }
}
