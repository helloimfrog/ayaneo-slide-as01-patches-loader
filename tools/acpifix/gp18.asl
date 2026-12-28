// Keeps the PCIe port of the AI unit (GP18, 00:08.2, above device 1022:1502) awake in standby.
// With SMU firmware 76.18.0 Linux hangs while it leaves S0i3 when PCIe ports are in D3. The Linux kernel keeps
// this same port in D0 on a TUXEDO laptop with this chip family (arch/x86/pci/fixup.c, quirk_tuxeo_rp_d3).
// Linux obeys _S0W only on a port that also has _PS0 (power managed by ACPI) and a valid _PRW.
// _PRW repeats the event of the SSD port GPP1, so no other wake event is switched on.
DefinitionBlock ("", "SSDT", 2, "AS01", "GP18D0", 0x00000001)
{
    External (\_SB.PCI0.GP18, DeviceObj)
    Scope (\_SB.PCI0.GP18)
    {
        Name (_PRW, Package (0x02) { 0x08, 0x04 })
        Name (_S0W, Zero)               // deepest state that can wake the machine: D0
        Method (_PS0, 0, NotSerialized) {}
        Method (_PS3, 0, NotSerialized) {}
    }
}
