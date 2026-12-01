// ThinkBook 14 G7+ IAH: 挂载在 \_SB.PC00.GFX0 下的纯声明式 PNLF（不触碰老式核显寄存器）
DefinitionBlock ("", "SSDT", 2, "TB14", "PnlfArl", 0x00001000)
{
    External (_SB_.PC00.GFX0, DeviceObj)

    Scope (\_SB.PC00.GFX0)
    {
        Device (PNLF)
        {
            Name (_HID, EisaId ("APP0002"))
            Name (_CID, "backlight")
            Name (_UID, 0x13)
            Method (_STA, 0, NotSerialized)
            {
                If (_OSI ("Darwin"))
                {
                    Return (0x0B)
                }
                Else
                {
                    Return (Zero)
                }
            }
        }
    }
}
