// ThinkBook 14 G7+ IAH: 仅对 Darwin 模拟 Windows _OSI 字符串（触控板 SBFG 需 >= 0x07DC），非 Darwin 原样透传
DefinitionBlock ("", "SSDT", 2, "TB14", "XOSI", 0x00001000)
{
    Method (XOSI, 1, NotSerialized)
    {
        If (_OSI ("Darwin"))
        {
            Name (WINV, Package (0x08)
            {
                "Windows 2015",
                "Windows 2016",
                "Windows 2017",
                "Windows 2017.2",
                "Windows 2018",
                "Windows 2020",
                "Windows 2021",
                "Windows 2022"
            })
            Return ((Match (WINV, MEQ, Arg0, MTR, Zero, Zero) != Ones))
        }
        Else
        {
            Return (_OSI (Arg0))
        }
    }
}
