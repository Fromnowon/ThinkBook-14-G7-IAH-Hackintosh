/*
 * ThinkBook 14 G7+ IAH (21TK / BIOS R6CN24WW) 专属 GPRW 防秒醒补丁
 *
 * 依据实机 DSDT 分析 (DSDT.dsl:L42429-42455)：
 *   - 根命名空间 Method (GPRW, 2, NotSerialized) 计算 Local0 = (SS1<<1)|(SS2<<2)|(SS3<<3)|(SS4<<4)
 *   - 因本机静态定义 SS1=SS2=SS3=0, SS4=1，Local0 恒为 0x10；
 *     即便 XHCI 设 DUWS=0 走 Else 分支，FindSetLeftBit(0x08) 仍恒返回 0x04，导致外设默认具备高 S 态唤醒能力。
 *   - 原厂 Method (GPRW, 2) 在 DSDT.aml 中为全表唯一字节序列 14 40 06 47 50 52 57 02。
 *
 * 需配合 OpenCore ACPI -> Patch：
 *   Find:    <1440064750525702>  (DSDT: Method (GPRW, 2) -> XPRW)
 *   Replace: <1440065850525702>
 *   Count:   1
 *
 * 作用：仅在 macOS (_OSI ("Darwin")) 下拦截已知易引发瞬间唤醒的设备 GPE：
 *   - 0x89: PC00.XHCI (USB 3.2 主控)
 *   - 0x80: PC00.TXHC / TXDC / TDM0 / TDM1 (Thunderbolt / USB4 控制器)
 *   - 0x86: PC00.GLAN (Intel I219-V 有线网卡)
 *   - 0x8A: PC00.HDAS (Intel SST HDA 音频控制器)
 *   - 0x8C: PC00.XDCI (USB Device 控制器)
 *   - 0x6D: 当 GP1E == 0 时以上设备共同回退的共用 GPE
 *   命中时返回 { Arg0, Zero } 禁止自动唤醒（电源键 PWRB 独立使用 0x1E/GPIO 不经 GPRW）；
 *   其余 GPE 与非 Darwin 系统（Windows 11）全部原样透传给 XPRW(Arg0, Arg1)。
 */
DefinitionBlock ("", "SSDT", 2, "TB14", "GPRW", 0x00001000)
{
    External (XPRW, MethodObj)

    Method (GPRW, 2, Serialized)
    {
        Name (TBPR, Package (0x02)
        {
            Zero,
            Zero
        })

        If (_OSI ("Darwin"))
        {
            If (((Arg0 == 0x89) || (Arg0 == 0x80) || (Arg0 == 0x86) || (Arg0 == 0x8A) || (Arg0 == 0x8C) || (Arg0 == 0x6D)))
            {
                TBPR [Zero] = Arg0
                TBPR [One] = Zero
                Return (TBPR)
            }
        }

        Return (XPRW (Arg0, Arg1))
    }
}
