/*
 * ThinkBook 14 G7+ IAH (21TK / BIOS R6CN24WW) 专属 BAT1 满电修正补丁
 * 改造自 labrouss/S0ixStandby acpi/SSDT-BATFULL.dsl
 *
 * 依据实机 DSDT 分析：
 *   - 电池设备真实路径：\_SB.PC00.LPCB.BAT1 (_HID = PNP0C0A)
 *   - 原厂 Method (_BST, 0, NotSerialized) 位于 DSDT.aml 唯一字节序列 14 45 0E 5F 42 53 54 00
 *   - 原厂同时具备 _BIX()，其第 3 项 (Index 3) 为上次满充容量 (Last Full Charge Capacity)
 *
 * 需配合 OpenCore ACPI -> Patch：
 *   Find:    <14450e5f42535400>  (BAT1 Method (_BST, 0) -> XBST)
 *   Replace: <14450e5842535400>
 *   Count:   1
 *
 * 作用：仅在 macOS (_OSI ("Darwin")) 下生效；若插电既不充电也不放电且电量 >= 97% 满充容量，
 * 对外返回等于满充容量，避免 powerd/GaugingMitigationActions 每隔几分钟频繁 DarkWake。
 * 非 Darwin 系统（Windows 11）直接透传原厂 XBST() 返回值。
 */
DefinitionBlock ("", "SSDT", 2, "TB14", "BatFull", 0x00001000)
{
    External (_SB_.PC00.LPCB.BAT1, DeviceObj)
    External (_SB_.PC00.LPCB.BAT1.XBST, MethodObj)
    External (_SB_.PC00.LPCB.BAT1._BIX, MethodObj)

    Scope (\_SB.PC00.LPCB.BAT1)
    {
        Name (FBST, Package (0x04)
        {
            Zero,
            Zero,
            Zero,
            Zero
        })

        Method (_BST, 0, Serialized)
        {
            Local0 = XBST ()
            If (!_OSI ("Darwin"))
            {
                Return (Local0)
            }

            Local1 = DerefOf (Local0 [Zero])
            If ((Local1 & 0x03))
            {
                Return (Local0)
            }

            Local2 = DerefOf (Local0 [0x02])
            Local3 = _BIX ()
            Local4 = DerefOf (Local3 [0x03])
            If (((Local2 == Zero) || (Local2 >= 0x7FFFFFFF) || (Local4 == Zero) || (Local4 >= 0x7FFFFFFF) || (Local2 >= Local4)))
            {
                Return (Local0)
            }

            If (((Local2 * 0x64) >= (Local4 * 0x61)))
            {
                FBST [Zero] = Local1
                FBST [One] = DerefOf (Local0 [One])
                FBST [0x02] = Local4
                FBST [0x03] = DerefOf (Local0 [0x03])
                Return (FBST)
            }

            Return (Local0)
        }
    }
}
