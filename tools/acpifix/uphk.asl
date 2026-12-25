// Standby hook. The stock UPEP _DSM calls EC0.UPHK (n) on every Modern Standby
// notification, but no stock table defines it.
// n: 3/4 screen off/on, 5/6 low power entry/exit, 7/8 standby entry/exit. 0 is only a query.
// Default build (menu E): only tells the modified EC that the OS is in standby. All fan logic is in the EC.
// -D DIRECT (menu D): stops the fan with the stock EC, through the fan override and fan PWM.
// EC RAM 0xB0-0xB8 is not referenced by the stock EC code or DSDT.
DefinitionBlock ("", "SSDT", 2, "AS01", "UPHK", 0x00000002)
{
    External (\_SB.PCI0.SBRG.EC0, DeviceObj)
    Scope (\_SB.PCI0.SBRG.EC0)
    {
        OperationRegion (UPHR, EmbeddedControl, Zero, 0xFF)
        Field (UPHR, ByteAcc, Lock, Preserve)
        {
            Offset (0x6B), UPT1, 8,     // fan temperature
            Offset (0x70), UPT2, 8,
            Offset (0xB0), UPFL, 8,     // 0x5A = standby, read by the modified EC
            UPC3, 8, UPC7, 8, UPC5, 8, UPC8, 8,     // call counters
            UPX1, 8, UPX2, 8,           // at the last 8: temperature, UPFL before it is cleared
            UPMX, 8, UPSC, 8            // highest temperature since screen off, seconds from the last 7 to 8
        }

#ifdef DIRECT
        Name (UPON, Zero)               // the fan is stopped by this table
#ifdef TRACE                            // acpiexec test: a small model of ports 4E/4F
        Name (TIX, Zero) Name (TST, Zero) Name (THI, Zero) Name (TLO, Zero)
        Name (TFL, Zero) Name (TPW, 0x4D)
        Method (UPAX, 1, Serialized) { TIX = Arg0 }
        Method (UPAD, 1, Serialized)
        {
            If ((TIX == 0x2E)) { TST = Arg0 Return (Zero) }
            If ((TST == 0x11)) { THI = Arg0 Return (Zero) }
            If ((TST == 0x10)) { TLO = Arg0 Return (Zero) }
            Debug = (((THI << 0x10) | (TLO << 0x08)) | Arg0)
            If ((THI == 0x18)) { TPW = Arg0 } Else { TFL = Arg0 }
            Return (Zero)
        }
        Method (UPTT, 1, Serialized) { UPT1 = Arg0 }
        Method (UPIN, 0, Serialized) { If ((THI == 0x18)) { Return (TPW) } Return (TFL) }
#else
        OperationRegion (UPPO, SystemIO, 0x4E, 0x02)
        Field (UPPO, ByteAcc, NoLock, Preserve) { UPIX, 8, UPDA, 8 }
        Method (UPAX, 1, Serialized) { UPIX = Arg0 }
        Method (UPAD, 1, Serialized) { UPDA = Arg0 }
        Method (UPIN, 0, Serialized) { Return (UPDA) }
#endif
        // 0 = fan override (XDATA 91C8, host D1C8), 1 = fan PWM (1804). No other address.
        Method (UPSE, 1, Serialized)
        {
            Local0 = 0xD1
            Local1 = 0xC8
            If (Arg0) { Local0 = 0x18 Local1 = 0x04 }
            UPAX (0x2E) UPAD (0x11) UPAX (0x2F) UPAD (Local0)
            UPAX (0x2E) UPAD (0x10) UPAX (0x2F) UPAD (Local1)
            UPAX (0x2E) UPAD (0x12) UPAX (0x2F)
        }
        Method (UPRD, 1, Serialized) { UPSE (Arg0) Return (UPIN ()) }
        Method (UPWR, 2, Serialized) { UPSE (Arg0) UPAD (Arg1) }

        // Back to automatic: a safe speed first, then the EC curve takes over.
        Method (UPAU, 0, Serialized)
        {
            Local0 = 0x05
            While ((UPON && Local0))
            {
                UPWR (One, 0x4D)
                UPWR (Zero, Zero)
                If ((UPRD (Zero) == Zero)) { UPON = Zero }
                Local0--
            }
        }

        // Stop the fan only from the state the stock EC leaves on a cool machine.
        Method (UPST, 1, Serialized)
        {
            If ((UPON || ((Arg0 == Zero) || (Arg0 >= 0x32)))) { Return (Zero) }
            If ((UPRD (Zero) != Zero)) { Return (Zero) }
            Local0 = UPRD (One)
            If (((Local0 != 0x4D) && (Local0 != 0x80))) { Return (Zero) }
            UPON = One
            UPWR (Zero, 0xA5)
            If ((UPRD (Zero) == 0xA5)) { UPWR (One, Zero) } Else { UPAU () }
            Return (Zero)
        }
#endif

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
#ifdef DIRECT
            Acquire (\_GL, 0xFFFF)
            If ((Arg0 == 0x05)) { UPST (Local7) }
            // Every exit gives the fan back: a busy machine may send no further call.
            If (((Arg0 == 0x04) || ((Arg0 == 0x06) || (Arg0 == 0x08)))) { UPAU () }
            Release (\_GL)
#else
            // 7 as well as 5: a busy device may keep the OS from ever sending 5. 6 keeps the flag.
            If (((Arg0 == 0x05) || (Arg0 == 0x07))) { UPFL = 0x5A }
            If (((Arg0 == 0x04) || (Arg0 == 0x08))) { UPFL = Zero }
#endif
            If ((Arg0 == 0x08))
            {
                UPX1 = Local7 UPX2 = Local6 UPC8++
                Local5 = ((Timer - UPTM) / 0x00989680)
                If ((Local5 > 0xFF)) { Local5 = 0xFF }
                UPSC = Local5
            }
            Return (Zero)
        }
    }
}
