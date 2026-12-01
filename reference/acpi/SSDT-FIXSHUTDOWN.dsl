// ThinkBook 14 G7+ IAH: S5 关机时清除 \_SB.PC00.XHCI 与 \_SB.PC00.TXHC 的 PMEE，防止关机变重启
DefinitionBlock ("", "SSDT", 2, "TB14", "FixShut", 0x00001000)
{
    External (ZPTS, MethodObj)
    External (_SB_.PC00.XHCI.PMEE, FieldUnitObj)
    External (_SB_.PC00.TXHC, DeviceObj)
    External (_SB_.PC00.TXHC._STA, MethodObj)
    External (_SB_.PC00.TXHC.PMEE, FieldUnitObj)

    Method (_PTS, 1, NotSerialized)
    {
        ZPTS (Arg0)
        If (_OSI ("Darwin"))
        {
            If ((0x05 == Arg0))
            {
                If (CondRefOf (\_SB.PC00.XHCI.PMEE))
                {
                    \_SB.PC00.XHCI.PMEE = Zero
                }

                If (CondRefOf (\_SB.PC00.TXHC.PMEE))
                {
                    If ((\_SB.PC00.TXHC._STA () & 0x01))
                    {
                        \_SB.PC00.TXHC.PMEE = Zero
                    }
                }
            }
        }
    }
}
