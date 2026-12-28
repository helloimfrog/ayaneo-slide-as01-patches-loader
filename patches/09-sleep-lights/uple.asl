// Puts the lights around the sticks out in standby and brings them back. The EC never does it by itself, because it
// takes Modern Standby for awake (README.md). uphk.asl in patches/04-sleep-fan calls UPLE.
DefinitionBlock ("", "SSDT", 2, "AS01", "UPLE", 0x00000001)
{
    External (\_SB.PCI0.SBRG.EC0, DeviceObj)
    Scope (\_SB.PCI0.SBRG.EC0)
    {
        // The lights are not in EC RAM, so they go through ports 4E/4F, like in the ayaneo-platform Linux driver.
        // UPAD selects byte D1xx of the host, which is XDATA 91xx. AGENTS.md rule 9 lists the bytes that may be
        // written; 91C8, just behind them, turns fan control off.
        OperationRegion (UPIO, SystemIO, 0x4E, 0x02)
        Field (UPIO, ByteAcc, NoLock, Preserve) { UPIX, 8, UPDT, 8 }
        Method (UPAD, 1)
        {
            UPIX = 0x2E UPDT = 0x11 UPIX = 0x2F UPDT = 0xD1
            UPIX = 0x2E UPDT = 0x10 UPIX = 0x2F UPDT = Arg0
            UPIX = 0x2E UPDT = 0x12 UPIX = 0x2F
        }
        Method (UPRD, 1) { UPAD (Arg0) Return (UPDT) }
        Method (UPWR, 2) { UPAD (Arg0) UPDT = Arg1 }

        // Registers 02-15 of a LED chip as the EC sets them while it is awake, but with every colour (03-0E) at 0.
        // 15 is the value of the Linux driver; the EC sets its own 40 again by itself.
        Name (UPLB, Buffer () { 0xBC, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7, 7, 7, 7, 7, 7 })
        Name (UPLS, Zero)               // 0 = lights not touched, 1 = taken from the EC, 2 = taken from software
        Name (UPLR, Zero)               // software: register 02 of the right and the left chip
        Name (UPLL, Zero)
        Method (UPLE, 1)                // 1 = out, 0 = back. Only the first call of each kind does anything
        {
            If (((UPLS != Zero) == (Arg0 != Zero))) { Return }
            If (Acquire (\_GL, 0x03E8)) { Return }
            If (Arg0)
            {
                If ((UPRD (0x87) == 0xA5))  // software holds the lights: switch the chips off, keep its colours
                {
                    UPLR = UPRD (0x72) UPLL = UPRD (0xB2)
                    UPWR (0x72, 0x31) UPWR (0xB2, 0x31)
                    UPLS = 0x02
                }
                Else
                {
                    UPWR (0x87, 0xA5)
                    Local0 = Zero
                    While ((Local0 < SizeOf (UPLB)))
                    {
                        Local1 = DerefOf (UPLB [Local0])
                        UPWR ((0x72 + Local0), Local1) UPWR ((0xB2 + Local0), Local1)
                        Local0++
                    }
                    UPLS = One
                }
                UPWR (0x86, One) UPWR (0xC6, One)   // the EC sends both blocks to the chips
            }
            Else
            {
                If ((UPLS == One)) { UPWR (0x87, Zero) }    // the EC sets the colours again
                Else { UPWR (0x72, UPLR) UPWR (0xB2, UPLL) UPWR (0x86, One) UPWR (0xC6, One) }
                UPLS = Zero
            }
            Release (\_GL)
        }
    }
}
