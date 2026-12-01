// ThinkBook 14 G7+ IAH: 在 Darwin 下置 STAS = 1，关闭 AWAC 并开启 DSDT 原生 PNP0B00 RTC
DefinitionBlock ("", "SSDT", 2, "TB14", "RtcAwac", 0x00001000)
{
    External (STAS, IntObj)

    Scope (\)
    {
        Method (_INI, 0, NotSerialized)
        {
            If (_OSI ("Darwin"))
            {
                STAS = One
            }
        }
    }
}
