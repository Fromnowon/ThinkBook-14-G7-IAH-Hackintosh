// ThinkBook 14 G7+ IAH: 在 Darwin 下屏蔽展开后的冗余根桥 PC02，防止双根桥与 AppleNVMe 冲突
DefinitionBlock ("", "SSDT", 2, "TB14", "Pc02Off", 0x00001000)
{
    External (_SB_.PC02, DeviceObj)

    Scope (\_SB.PC02)
    {
        Method (_STA, 0, NotSerialized)
        {
            If (_OSI ("Darwin"))
            {
                Return (Zero)
            }
            Else
            {
                Return (0x0F)
            }
        }
    }
}
