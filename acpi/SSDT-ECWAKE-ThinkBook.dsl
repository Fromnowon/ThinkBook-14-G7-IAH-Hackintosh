/*
 * ThinkBook 14 G7+ IAH (21TK / BIOS R6CN24WW) 专属 ECWK DarkWake 载体设备
 *
 * 依据实机 DSDT 分析：
 *   - \_SB.PC00.LPCB.EC0 (_GPE = 0x6E) 承载电源键 (_Q33)、合开盖 (_Q15)、键盘唤醒与热切换 (_Q47)；
 *   - 若直接挂在 LID0._PRW，任何 GPE 0x6E 中断均会被 macOS 当作用户开盖并点亮屏幕；
 *   - 因此仅在 macOS (_OSI ("Darwin")) 下声明独立唤醒代理设备 ECWK (_HID="TBEC0001", _PRW={0x6E, 0x03})，
 *     默认唤醒为静默 DarkWake，再由配套 ThinkBookECWake.kext v1.1.0 仅在真实电源键/开盖/键盘时提升全唤醒。
 *   - 非 macOS 系统（如 Win11）下 _STA 返回 Zero 且 _PRW 保持 Zero，彻底隔离不污染。
 */
DefinitionBlock ("", "SSDT", 2, "TB14", "EcWake", 0x00001000)
{
    External (_SB_.PC00.LPCB, DeviceObj)

    Scope (\_SB.PC00.LPCB)
    {
        Device (ECWK)
        {
            Name (_HID, "TBEC0001")  // _HID: Hardware ID

            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                If (_OSI ("Darwin"))
                {
                    Return (0x0F)
                }

                Return (Zero)
            }

            Method (_PRW, 0, NotSerialized)  // _PRW: Power Resources for Wake
            {
                If (_OSI ("Darwin"))
                {
                    Return (Package (0x02)
                    {
                        0x6E,
                        0x03
                    })
                }

                Return (Package (0x02)
                {
                    0x6E,
                    Zero
                })
            }
        }
    }
}
