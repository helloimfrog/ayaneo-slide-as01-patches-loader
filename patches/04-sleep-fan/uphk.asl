// Standby hook. The stock UPEP _DSM calls EC0.UPHK (n) on every Modern Standby
// notification, but no stock table defines it.
// n: 3/4 screen off/on, 5/6 low power entry/exit, 7/8 standby entry/exit. 0 is only a query.
// It tells the modified EC that the OS is in standby. All fan logic is in the EC. It also calls UPLE, the table of
// patches/09-sleep-lights, if that is loaded: only one table can define UPHK.
// EC RAM 0xB0-0xB8 is not referenced by the stock EC code or DSDT.
DefinitionBlock ("", "SSDT", 2, "AS01", "UPHK", 0x00000003)
{
    External (\_SB.PCI0.SBRG.EC0, DeviceObj)
    External (\_SB.PCI0.SBRG.EC0.UPLE, MethodObj)
    Scope (\_SB.PCI0.SBRG.EC0)
    {
        OperationRegion (UPHR, EmbeddedControl, Zero, 0xFF)
        Field (UPHR, ByteAcc, Lock, Preserve)
        {
            Offset (0x6B), UPT1, 8,     // fan temperature
            Offset (0xB0), UPFL, 8,     // 0x5A = standby, read by the modified EC
            UPC3, 8, UPC7, 8, UPC5, 8, UPC8, 8,     // call counters
            UPX1, 8, UPX2, 8,           // at the last 8: temperature, UPFL before it is cleared
            UPMX, 8, UPSC, 8            // highest temperature since screen off, seconds from the last 7 to 8
        }

        Name (UPTM, Zero)               // time of the last 7
        Method (UPHK, 1, Serialized)
        {
            If ((Arg0 == Zero)) { Return (Zero) }
            Local7 = UPT1
            Local6 = UPFL
            If ((Arg0 == 0x03)) { UPC3++ UPMX = Zero }
            If ((Arg0 == 0x05)) { UPC5++ }
            If ((Arg0 == 0x07)) { UPC7++ UPTM = Timer }
            If ((Local7 > UPMX)) { UPMX = Local7 }
            // 7 as well as 5: a busy device may keep the OS from ever sending 5. 6 keeps the flag.
            If (((Arg0 == 0x05) || (Arg0 == 0x07))) { UPFL = 0x5A }
            If (((Arg0 == 0x04) || (Arg0 == 0x08))) { UPFL = Zero }
            If ((Arg0 == 0x08))
            {
                UPX1 = Local7 UPX2 = Local6 UPC8++
                Local5 = ((Timer - UPTM) / 0x00989680)
                If ((Local5 > 0xFF)) { Local5 = 0xFF }
                UPSC = Local5
            }
            // Last, so that the lights can never keep the fan flag from being set
            If (CondRefOf (UPLE))
            {
                If (((Arg0 == 0x05) || (Arg0 == 0x07))) { UPLE (One) }
                If (((Arg0 == 0x04) || (Arg0 == 0x08))) { UPLE (Zero) }
            }
            Return (Zero)
        }
    }
}
