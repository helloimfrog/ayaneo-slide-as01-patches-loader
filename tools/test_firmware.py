"""Offline regression tests. Only edit in-memory copies and temporary files."""
from contextlib import redirect_stdout
from hashlib import sha256
from io import StringIO
from pathlib import Path
import re
from shutil import which
from subprocess import DEVNULL, run
import tarfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import build_bios_acpi
import build_ec_sleepfan
import ec8051
import patch_acpi
import verify_stock as stock


class ECAnalysisTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.path = stock.ROOT / "ec/ITE_Eii_00_AS01_A_V02001B.T6.bin"
        cls.data = cls.path.read_bytes()

    def test_layout_guards(self):
        with self.assertRaises(ValueError):
            ec8051.EC(self.data[:-1])
        for offset in (0x4E, 0x0618, 0x0628, 0x300D, 0x3050, 0x3054, 0x4416):
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                data = bytearray(self.data)
                data[offset] ^= 1
                ec8051.EC(data)

    def test_bank_boundaries(self):
        data = bytearray(self.data)
        data[0x7FFF] = 0x74  # MOV A,#imm, operand at banked CODE 8000
        data[0x8000] = 1
        data[0x10000] = 2
        data[0xFFFF] = 0x74
        ec = ec8051.EC(data)
        self.assertEqual(ec.ins(0, 0x7FFF)[1], "MOV A,#01h")
        self.assertEqual(ec.ins(1, 0x7FFF)[1], "MOV A,#02h")
        for bank, pc in ((0, 0xFFFF), (1, 0x10000), (2, 0x8000), (-1, 0)):
            with self.subTest(bank=bank, pc=pc), self.assertRaises(ValueError):
                ec.ins(bank, pc)

    def test_split_matches_ghidra_inputs(self):
        ec = ec8051.EC(self.data)
        expected = (
            "0266c7389a99ae1a016cdbc23ad88f161c4a16b20c88873c8e0d144d81ebb0c9",
            "0cbe3b0de67d83a851a20f51368e1d0cc1cf4281e40a386d59df4ee46343e5f0",
        )
        for bank, digest in enumerate(expected):
            self.assertEqual(sha256(ec.split(bank)).hexdigest(), digest)

    def test_interrupt_table_is_followed(self):
        functions = ec8051.EC(self.data).functions()
        for handler in (0x0117, 0x025E, 0x05C8):
            self.assertIn((0, handler), functions)

    def test_xref_reports_unreached_matches(self):
        out = StringIO()
        with redirect_stdout(out):
            ec8051.main(["ec8051.py", str(self.path), "xref", "1804"])
        lines = out.getvalue().splitlines()
        self.assertIn("func 0:A5D4  at A5E2", lines)
        self.assertEqual([line.split()[-1] for line in lines if line.startswith("unreached")],
                         ["0A476", "0A579", "0CAD0", "0CB6B", "0CB8B"])

    def test_occupied_scratch_space(self):
        data = bytearray(self.data)
        data[ec8051.FREE] = 0x22
        with self.assertRaisesRegex(ValueError, "occupied"):
            ec8051.EC(data).split(0)

    def test_split_does_not_clobber_existing_bank(self):
        with TemporaryDirectory() as temp:
            existing = Path(temp) / "bank1.bin"
            existing.write_bytes(b"keep")
            with self.assertRaisesRegex(ValueError, "unused"):
                ec8051.main(["ec8051.py", str(self.path), "split", temp])
            self.assertEqual(existing.read_bytes(), b"keep")
            self.assertFalse((Path(temp) / "bank0.bin").exists())


class StockTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rom = next(stock.ROOT.glob("bios/32G/E.AS01*")).read_bytes()

    def test_hash_mismatch(self):
        with TemporaryDirectory() as temp, patch.object(stock, "ROOT", Path(temp)):
            first = (stock.TOOLS / "stock.sha256").read_text(encoding="utf-8").splitlines()[0]
            path = Path(temp) / first.split("  ", 1)[1]
            path.parent.mkdir(parents=True)
            path.write_bytes(b"corrupt")
            with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
                stock.main()

    def test_ram_variant_with_same_uma(self):
        with self.assertRaisesRegex(ValueError, "RAM variant"):
            stock.check_bios(self.rom, "64G")

    def test_apcb_checksum_and_copy_are_independent(self):
        data = bytearray(self.rom)
        base = stock.SMALL[-1]
        data[base + 0x11D] += 1
        with self.assertRaisesRegex(ValueError, "checksum"):
            stock.check_bios(data, "32G")
        data[base + 0x10] -= 1
        with self.assertRaisesRegex(ValueError, "differs"):
            stock.check_bios(data, "32G")

    def test_slot_mismatch(self):
        data = bytearray(self.rom)
        data[stock.SLOT_B + 0x1000] ^= 1
        with self.assertRaisesRegex(ValueError, "slot A and slot B"):
            stock.check_bios(data, "32G")

    def test_pei_mismatch(self):
        data = bytearray(self.rom)
        data[0x1D00000] ^= 1
        with self.assertRaisesRegex(ValueError, "PEI copies"):
            stock.check_bios(data, "32G")


def host_test(folder):
    """Compile acpifix.c for this machine and return the program."""
    (folder / "patches.h").write_text(patch_acpi.header())
    run(["clang", "-DHOST_TEST", f"-I{folder}", stock.TOOLS / "acpifix/acpifix.c", "-o", folder / "t"], check=True)
    return folder / "t"


class ACPITests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.roms = {v: next((stock.ROOT / "bios" / v).glob("E.AS01_*")).read_bytes() for v in stock.VARIANTS}
        cls.fv = build_bios_acpi.unpack(cls.roms["32G"])
        cls.tables = {g: cls.table(cls.fv, g) for g in patch_acpi.GROUPS}

    @staticmethod
    def table(fv, group):
        start, size = build_bios_acpi.TABLES[group.removesuffix("-linux")]
        return fv[start:start + size]

    def test_only_expected_bytes_change(self):
        expected = {
            "ac": [9, 0x7DFF, 0x7FF5, 0x7FF6, 0x7FF7, 0x800A, 0x800B, 0x800C, 0x82C6,
                   0x84EE, 0x84EF, 0x84F0, 0x8537, 0x8538, 0x8539],
            "button": [9, 0x86D],
            "heartbeat": [9, *range(0x85E, 0x866)],
            "backlight": [9, *range(0x1AC9, 0x1B01)],
            "backlight-linux": [9, *range(0x1AC9, 0x1AEB), *range(0x1AEC, 0x1B01)],  # 0x1AEB: the same in both
        }
        for group, old in self.tables.items():
            new = patch_acpi.apply(old, group)
            changed = [i for i, (a, b) in enumerate(zip(old, new)) if a != b]
            self.assertEqual((len(new), sum(new) % 256), (len(old), 0))
            if group in expected:
                self.assertEqual(changed, expected[group])
            else:
                self.assertTrue(set(changed) <= {9, *range(0x75F9, 0x76FF)})

    def test_other_ram_variants_have_the_same_tables(self):
        for variant in ("16G", "64G"):
            fv = self.roms[variant]
            data = build_bios_acpi.lzma.LZMADecompressor().decompress(fv[build_bios_acpi.START:build_bios_acpi.END])
            for group, table in self.tables.items():
                self.assertEqual(data.count(table), 1, (variant, group))

    def test_refuses_wrong_or_patched_tables(self):
        for group, table in self.tables.items():
            with self.assertRaisesRegex(ValueError, "already patched"):
                patch_acpi.apply(patch_acpi.apply(table, group), group)
            with self.assertRaisesRegex(ValueError, "checksum"):
                patch_acpi.apply(table[:-1] + bytes([table[-1] ^ 1]), group)
            with self.assertRaisesRegex(ValueError, "length"):
                patch_acpi.apply(table[:-1], group)
        with self.assertRaisesRegex(ValueError, "wrong table"):
            patch_acpi.apply(self.tables["ac"], "button")

    @unittest.skipUnless(which("iasl") and which("acpiexec"), "needs acpica")
    def test_heartbeat_is_off(self):
        """APMF in acpiexec. Slack mode (Linux without acpi=strict) answers function 4, so amd_pmf repeats it for ever."""
        stock_table = self.tables["heartbeat"]
        start = self.fv.index(b"OEMPMF\0\0") - 16
        oem = self.fv[start:start + int.from_bytes(self.fv[start + 4:start + 8], "little")]

        def call(table, *options):
            table = bytearray(table.replace(b"OPM4", b"APX4"))  # AmdCpmPmfDxe does this at boot
            table[9] = (table[9] - sum(table)) % 256
            with TemporaryDirectory() as tmp:
                tmp = Path(tmp)
                (tmp / "d.asl").write_text('DefinitionBlock ("", "DSDT", 2, "T", "T", 1) { Method (M460, 7) {} '
                                           'Method (M013, 4) { Return (0) } Method (M011, 4) { Return (0) } }')
                run(["iasl", "-p", tmp / "d", tmp / "d.asl"], check=True, capture_output=True)
                (tmp / "p.aml").write_bytes(table)
                (tmp / "o.aml").write_bytes(oem)
                script = "evaluate \\_SB.PMF.APMF 4 0;evaluate \\_SB.PMF.APMF 1 0;evaluate \\_SB.DPX4"
                out = run(["acpiexec", "-di", *options, "-fv", "0x3C", "-b", script, tmp / "d.aml", tmp / "p.aml", tmp / "o.aml"],
                          capture_output=True, text=True, cwd=tmp, timeout=30).stdout
            answered = "No object was returned from evaluation of \\_SB.PMF.APMF" not in out
            data = bytes.fromhex(re.search(r"0000: ((?:[0-9A-F]{2} ){16})", out)[1])
            return answered, data[:11], int.from_bytes(data[11:15], "little"), "00000000D6040001" in out

        self.assertEqual(call(stock_table, "-es")[0::2], (True, 0x3C3C3C3C))   # repeats
        self.assertEqual(call(stock_table)[0::2], (False, 0x3C3C3C3C))         # acpi=strict: stops after the first
        self.assertTrue(call(stock_table, "-es")[3])                           # and each one writes to port 80h
        fixed = call(patch_acpi.apply(stock_table, "heartbeat"), "-es")
        self.assertEqual(fixed[2], 0)                                          # interval 0: amd_pmf never starts it
        self.assertEqual(fixed[1], call(stock_table, "-es")[1])                # the other parameters are unchanged

    @unittest.skipUnless(which("iasl") and which("acpiexec"), "needs acpica")
    def test_backlight_range(self):
        """ATIF function 10h in acpiexec, with the data of table $A80 in AmdCpmOemInitPeim (AGENTS.md 4.9)."""
        data = "19 00 00 00 00 50 32 26 DA 06 19 40 23 4C 2D 66 37 7F 41 99 4B B2 00 00 00"

        def answer(table):
            with TemporaryDirectory() as tmp:
                tmp = Path(tmp)
                (tmp / "d.asl").write_text(
                    'DefinitionBlock ("", "DSDT", 2, "T", "T", 1) {'
                    ' External (\\_SB.PCI0.PBC.VGA.ATIF, MethodObj)'
                    ' Name (M133, 1) Name (QBTC, Buffer () { ' + ", ".join("0x" + b for b in data.split()) + ' })'
                    ' Method (M460, 7) {} Method (M043, 3) { Return (0) }'
                    ' Method (M049, 2) { Return (DerefOf (QBTC [Arg1 - 0xD4])) }'
                    ' Method (M04A, 2) { Return (M049 (Arg0, Arg1) | (M049 (Arg0, Arg1 + 1) << 8)) }'
                    ' Method (TEST) { Return (\\_SB.PCI0.PBC.VGA.ATIF (0x10, Buffer () { 3, 0, 1 })) }'
                    ' Device (\\_SB.PCI0) { Name (_ADR, 0) Device (PBC) { Name (_ADR, 1) Device (VGA) { Name (_ADR, 0) } } } }')
                run(["iasl", "-p", tmp / "d", tmp / "d.asl"], check=True, capture_output=True)
                (tmp / "g.aml").write_bytes(table)
                out = run(["acpiexec", "-b", "evaluate \\TEST", tmp / "d.aml", tmp / "g.aml"],
                          capture_output=True, text=True, cwd=tmp, timeout=30).stdout
            rows = re.findall(r"00[01]0: ((?:[0-9A-F]{2} ){16})", out)
            self.assertGreaterEqual(len(rows), 2, out[-3000:])
            return " ".join("".join(rows[:2]).split()[:30])

        old = self.tables["backlight"]
        self.assertEqual(answer(old)[:len(data)], data)
        windows, linux = (bytes.fromhex(answer(patch_acpi.apply(old, g))) for g in ("backlight", "backlight-linux"))
        # 30 bytes, same default levels, new lowest level, same highest level, 10 curve points
        self.assertEqual(windows[:10], bytes.fromhex("1E 00 00 00 00 50 32 06 DA 0A"))
        self.assertEqual(linux[:10], bytes.fromhex("1E 00 00 00 00 50 32 03 DA 0A"))
        percent, level = [0, *windows[10::2], 100], [6, *windows[11::2], 218]
        # The rules of validate_ext_backlight_caps() in AMD's power module, which ignores the table otherwise.
        self.assertEqual((percent, level), (sorted({*percent}), sorted({*level})))
        self.assertGreaterEqual(linux[-1], 218)  # so that a newer Linux, which has that module, ignores this one

        def linux_level(user):
            """convert_brightness_from_user() of Linux 7.0, which gets percentage and signal in the other order."""
            points, b = [*zip(linux[10::2], linux[11::2])], round(255 * user / 100)
            left, right = max([(0, 0)] + [p for p in points if p[1] <= b]), min(p for p in points if p[1] >= b)
            percent = left[0] + (right[0] - left[0]) * (b - left[1]) / (right[1] - left[1] or 1)
            return 3 + 215 / 218 * (3 + round(round(percent) * b / 101) * 215 / 255)

        steps = [linux_level(p) for p in range(0, 101, 10)]
        for wanted, got in zip([6, *level[1:10], 218], steps):  # both systems get the same light
            self.assertAlmostEqual(got / wanted, 1, delta=0.06)
        for a, b in zip(level, level[1:10]):                    # and every step up to 90 % can be seen
            self.assertGreater(b / a, 1.25)

    def test_signal_is_only_for_the_rom(self):
        self.assertNotIn("signal", patch_acpi.header())
        new = patch_acpi.apply(self.tables["ac"], "signal")
        self.assertEqual((len(new), sum(new) % 256, new.count(b"UPHK"), new.count(b"ECWT")), (34326, 0, 1, 0))
        changed = {i for i, (a, b) in enumerate(zip(self.tables["ac"], new)) if a != b}
        self.assertTrue(changed <= {9, *range(0x8244, 0x827D)})

    @unittest.skipUnless(which("iasl") and which("acpiexec"), "needs acpica")
    def test_patched_dsdt_sets_the_standby_flag(self):
        """The whole patched DSDT in acpiexec: the flag after each call, and AC state with the EC bit clear."""
        table = self.tables["ac"]
        for group in ("ac", "touch", "signal"):
            table = patch_acpi.apply(table, group)
        ec, calls = "\\_SB.PCI0.SBRG.EC0.", (3, 7, 5, 6, 0, 3, 8, 5, 4, 7, 6, 4)
        with TemporaryDirectory() as tmp:
            (Path(tmp) / "d.aml").write_bytes(table)
            script = ";".join(f"evaluate {ec}UPHK {n};evaluate {ec}UPFL" for n in calls)
            out = run(["acpiexec", "-b", script + f";evaluate {ec}ADP1._PSR;evaluate {ec}ADP1._STA;evaluate \\_SB.ACAD._STA",
                       Path(tmp) / "d.aml"], capture_output=True, text=True, cwd=tmp, timeout=40).stdout
        flags = [int(v, 16) for v in re.findall(r"UPFL.*?\[Integer\] = ([0-9A-F]+)", out, re.S)]
        self.assertEqual(flags, [0, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0, 0x5A, 0, 0x5A, 0x5A, 0], out[-3000:])
        self.assertRegex(out, r"(?s)ACAD\._STA.*?\[Integer\] = 0+\b")

    @unittest.skipUnless(which("clang"), "clang not installed")
    def test_c_patcher_matches_python(self):
        with TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            program = host_test(tmp)
            for number, (group, table) in enumerate(self.tables.items()):
                (tmp / "in").write_bytes(table)
                self.assertEqual(run([program, tmp / "in", tmp / "out", str(number)]).returncode, 0)
                self.assertEqual((tmp / "out").read_bytes(), patch_acpi.apply(table, group))
                self.assertEqual(run([program, tmp / "out", tmp / "no", str(number)]).returncode, 1)
                (tmp / "in").write_bytes(table[:-1] + bytes([table[-1] ^ 1]))
                self.assertEqual(run([program, tmp / "in", tmp / "no", str(number)]).returncode, 1)
                self.assertFalse((tmp / "no").exists())

    @unittest.skipUnless(which("clang"), "clang not installed")
    def test_loader_recognizes_the_ec(self):
        """The probe tells the EC images apart and always leaves the flag clear and the fan as it was."""
        with TemporaryDirectory() as tmp:
            program = host_test(Path(tmp))
            states = {}
            for kind in range(4):  # vendor, modified, silent, other version
                for flag in (0, 0x5A):
                    out = run([program, "ec", str(kind), str(flag)], capture_output=True, text=True, check=True, timeout=20).stdout.split()
                    result = dict(zip(out[::2], map(int, out[1::2])))
                    if kind < 2:  # the loader does not probe or write to an EC that it does not know
                        self.assertLessEqual(result["MS"], 11000, (kind, out))
                        self.assertEqual((result["FLAG"], result["PWM"], result["KEPT"]), (0, 77, 0), (kind, out))
                    else:
                        self.assertEqual(result["FLAG"], flag, (kind, out))
                    states.setdefault(kind, set()).add(result["STATE"])
            self.assertTrue(all(len(s) == 1 for s in states.values()), states)
            self.assertNotIn(states[1], [states[0], states[2], states[3]])

    @unittest.skipUnless(which("clang"), "clang not installed")
    def test_loader_sha256(self):
        with TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            program = host_test(tmp)
            for size in (1, 55, 56, 63, 64, 65, 119, 120, 100003):
                (tmp / "in").write_bytes(self.roms["32G"][0x1000000:0x1000000 + size])
                out = run([program, tmp / "in", "-", "sha"], capture_output=True, text=True, check=True).stdout
                self.assertEqual(out, sha256((tmp / "in").read_bytes()).hexdigest(), size)

    def test_rom_builder(self):
        rom = self.roms["32G"]
        out, changes = build_bios_acpi.build(rom, ["ac"])
        start, end = build_bios_acpi.START, build_bios_acpi.END
        self.assertEqual((out[:start], out[end:]), (rom[:start], rom[end:]))
        self.assertEqual(len(changes), 15)
        everything, changes = build_bios_acpi.build(rom, list(patch_acpi.ROM_GROUPS))
        self.assertEqual((everything[:start], everything[end:]), (rom[:start], rom[end:]))
        dsdt, gpio = build_bios_acpi.TABLES["ac"][0], build_bios_acpi.TABLES["button"][0]
        pmf, gfx = build_bios_acpi.TABLES["heartbeat"][0], build_bios_acpi.TABLES["backlight"][0]
        allowed = {dsdt + 9, *(dsdt + i for i in (0x7DFF, *range(0x7FF5, 0x800D), 0x82C6, *range(0x84EE, 0x853A))),
                   *range(dsdt + 0x75F9, dsdt + 0x76FF), *range(dsdt + 0x8244, dsdt + 0x827D), gpio + 9, gpio + 0x86D,
                   pmf + 9, *range(pmf + 0x85E, pmf + 0x866), gfx + 9, *range(gfx + 0x1AC9, gfx + 0x1B01)}
        self.assertTrue({at for at, _, _ in changes} <= allowed)
        for variant in ("16G", "64G"):
            with self.assertRaisesRegex(ValueError, "main FV"):
                build_bios_acpi.build(self.roms[variant], ["ac"])
        with self.assertRaisesRegex(ValueError, "as01-dump"):
            build_bios_acpi.main(["x", "in.rom", "/tmp/out.rom"])


def run_8051(code, pc, xdata):
    """Run bank 0 code until its RET. Only the opcodes of the fan routines; anything else fails."""
    a = b = c = dptr = steps = 0
    stack = [None]
    while pc is not None:
        steps += 1
        if steps > 500:
            raise AssertionError("no RET")
        op, x, y = code[pc], code[pc + 1], code[pc + 2]
        rel = x - 256 if x > 127 else x
        if op == 0x00: pc += 1
        elif op == 0x90: dptr = x << 8 | y; pc += 3
        elif op == 0xE0: a = xdata[dptr]; pc += 1
        elif op == 0xF0: xdata[dptr] = a; pc += 1
        elif op == 0xE4: a = 0; pc += 1
        elif op == 0x74: a = x; pc += 2
        elif op == 0x7F: pc += 2  # MOV R7: not used by this code
        elif op == 0x64: a ^= x; pc += 2
        elif op == 0x24: c, a = divmod(a + x, 256); pc += 2
        elif op == 0x94: value = a - x - c; c = int(value < 0); a = value & 255; pc += 2
        elif op == 0x54: a &= x; pc += 2
        elif op == 0x44: a |= x; pc += 2
        elif op == 0x04: a = (a + 1) & 255; pc += 1
        elif op == 0x80: pc += 2 + rel
        elif op == 0xB4: c = int(a < x); pc += 3 + ((y ^ 128) - 128) * (a != x)
        elif op == 0x20 and x == 0xE4: pc += 3 + ((y ^ 128) - 128) * bool(a & 16)
        elif op == 0xD3: c = 1; pc += 1
        elif op == 0xC3: c = 0; pc += 1
        elif op == 0x75 and x == 0xF0: b = y; pc += 3
        elif op == 0xA4: b, a = divmod(a * b, 256); c = 0; pc += 1
        elif op == 0x60: pc += 2 + rel * (a == 0)
        elif op == 0x70: pc += 2 + rel * (a != 0)
        elif op == 0x40: pc += 2 + rel * (c == 1)
        elif op == 0x50: pc += 2 + rel * (c == 0)
        elif op == 0x30 and x == 0xE7: pc += 3 + (0 if a & 128 else (y ^ 128) - 128)
        elif op == 0x02: pc = x << 8 | y
        elif op == 0x12: stack.append(pc + 3); pc = x << 8 | y
        elif op == 0x22: pc = stack.pop()
        else: raise AssertionError(f"opcode {op:#x} at {pc:#x}")
    return xdata


@unittest.skipUnless(which("iasl") and which("acpiexec"), "needs acpica")
class StandbyHookTests(unittest.TestCase):
    """uphk.asl and gp18.asl in acpiexec."""
    EC = "\\_SB.PCI0.SBRG.EC0."

    # Linux s2idle.c: functions 2-5 of the AMD UUID are masked out on this DSDT, so only the
    # Microsoft UUID is used. The second order is for a kernel that calls both.
    LINUX = (([3, 7, 5], [6, 8, 4]), ([5, 7, 3, 3, 7, 5], [4, 6, 8, 4, 8, 6]))

    def calls(self, commands):
        """Run commands on DSDT + standby table; return the output."""
        with TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "dsdt.asl").write_text(
                'DefinitionBlock ("", "DSDT", 2, "T", "T", 1) { Scope (\\_SB) { Device (PCI0) { Name (_ADR, 1) Device (GP18) { Name (_ADR, 0x00080002) } Device (SBRG) { Name (_ADR, 1)'
                ' Device (EC0) { Name (_HID, EisaId ("PNP0C09")) } } } } }')
            for source in (tmp / "dsdt.asl", stock.TOOLS / "acpifix/uphk.asl", stock.TOOLS / "acpifix/gp18.asl"):
                run(["iasl", "-p", tmp / source.stem, source], check=True, capture_output=True)
            script = ";".join(f"evaluate {c if c[0] == chr(92) else self.EC + c}" for c in commands)
            out = run(["acpiexec", "-b", script, tmp / "dsdt.aml", tmp / "uphk.aml", tmp / "gp18.aml"],
                      capture_output=True, text=True, cwd=tmp, timeout=30).stdout
        self.assertNotIn("Exception", out.split("evaluate", 1)[-1])
        return out

    def test_port_can_only_wake_from_d0(self):
        """Linux needs all three objects to keep the port on: _PS0, a wake event and _S0W = 0."""
        out = self.calls(["\\_SB.PCI0.GP18." + name for name in ("_S0W", "_PRW", "_PS0")])
        self.assertEqual([int(v, 16) for v in re.findall(r"\[Integer\] = ([0-9A-F]+)", out)], [0, 8, 4], out)
        self.assertNotIn("failed", out)

    def test_linux_call_order(self):
        for enter, leave in self.LINUX:
            with self.subTest(enter=enter):
                enter, leave = ([f"UPHK {n}" for n in part] for part in (enter, leave))
                self.assertEqual(self.flags([*enter, "?", *leave, "?"]), [0x5A, 0])

    def flags(self, commands):
        """The flag for the modified EC at each "?"."""
        out = self.calls([c.replace("?", "UPFL") for c in commands])
        return [int(v, 16) for v in re.findall(r"UPFL.*?\[Integer\] = ([0-9A-F]+)", out, re.S)]

    def test_flag_is_set_on_standby_entry_without_low_power(self):
        self.assertEqual(self.flags(["UPHK 3", "?", "UPHK 7", "?", "UPHK 5", "UPHK 6", "?", "UPHK 8", "?"]), [0, 0x5A, 0x5A, 0])
        self.assertEqual(self.flags(["UPHK 5", "UPHK 6", "UPHK 5", "?", "UPHK 4", "?"]), [0x5A, 0])

    def test_wake_report(self):
        out = self.calls(["UPHK 3", "UPHK 7", "UPHK 8", "UPX2", "UPSC"])
        values = [int(v, 16) for v in re.findall(r"UP(?:X2|SC).*?\[Integer\] = ([0-9A-F]+)", out, re.S)]
        self.assertEqual(values, [0x5A, 0], out)


class SleepFanTests(unittest.TestCase):
    """The three fan routines, vendor code against patched code, on every temperature."""
    FANS = {0xA57E: 0x1803, 0xA2B4: 0x1804, 0xA62D: 0x1807}  # A2B4h: jump to the main fan

    @classmethod
    def setUpClass(cls):
        cls.stock = (stock.ROOT / "ec/ITE_Eii_00_AS01_A_V02001B.T6.bin").read_bytes()
        cls.mod = build_ec_sleepfan.build(cls.stock)
        cls.fifth = build_ec_sleepfan.build(cls.stock, build_ec_sleepfan.PATCHES_V5)

    def fans(self, code, t1, t2=0, flag=0, state=1, manual=0, acpi=0x80, pwm=0x33, speed=0):
        xdata = {0x046B: t1, 0x0470: t2, 0x04B0: flag, 0x00B0: state, 0x91C8: manual, 0x00D0: acpi, 0x04B9: speed,
                 0x1803: 0x33, 0x1804: pwm, 0x1807: 0x33}
        for routine in self.FANS:
            run_8051(code, routine, xdata)
        return xdata

    def test_only_expected_bytes_change(self):
        changed = [i for i, (a, b) in enumerate(zip(self.stock, self.mod)) if a != b]
        self.assertEqual(len(self.mod), 0x20000)
        self.assertTrue(set(changed) <= {0xA2B5, 0xA2B6, 0xA019, 0xA01A, 0xC465, 0xC466, *range(0xFCEE, 0xFCEE + 87 + 8)})
        self.assertEqual(self.mod[0x4D], 0x7F)

    def test_low_battery_keeps_the_pwm_setup(self):
        def light(code, percent, charger, state, acpi):
            return run_8051(code, 0x9FFC, {0x1609: charger, 0x00B0: state, 0x00D0: acpi, 0x050F: percent, 0x1601: 0,
                                           0x1610: 0, 0x1611: 0, 0x180B: 0x0F, 0x180C: 2, 0x1853: 0, 0x1854: 0, 0x1855: 0})
        for percent in range(101):
            for charger in (0, 0x10):
                for state in (0, 1):
                    for acpi in (0, 0x80):
                        args = (charger, state, acpi)
                        old, new = light(self.stock, percent, *args), light(self.mod, percent, *args)
                        broken = percent <= 15 and args == (0, 1, 0x80)
                        self.assertEqual(old[0x180B] == 0x0E, broken, (percent, args))
                        self.assertEqual((new[0x180B], new[0x180C]), (0x0F, 2))
                        self.assertEqual(new, light(self.stock, 16, *args) | {0x050F: percent} if broken else old)

    def test_matches_the_published_low_battery_patch(self):
        only = build_ec_sleepfan.build(self.stock, [build_ec_sleepfan.BATTERY])
        self.assertEqual(sha256(only).hexdigest(), "336d911a158b17d4160d1c26ae411aca8c6d94332bfdc5af705edb3d79233fce")

    def test_simulator_reproduces_the_documented_curve(self):
        for t in range(256):
            want = 0x4D if t <= 50 else 0xFF if t >= 70 else (9 * t + 0x8B) & 255
            self.assertEqual(self.fans(self.stock, t)[0x1804], want, t)

    def test_awake_is_identical_to_the_vendor_image(self):
        for t in range(256):
            for t2 in (0, 45, 60, 70, 255):
                for state in (0, 1, 3, 4, 5, 6, 0x81, 0x84):
                    for flag in (0, 1, 0xA5, 0xFF):
                        for manual, acpi in ((0, 0x80), (0xA5, 0x80), (0, 0)):
                            args = (t, t2, flag, state, manual, acpi)
                            want = self.fans(self.stock, *args)
                            if state != 1:
                                want[0x04B0] = 0
                            self.assertEqual(self.fans(self.mod, *args), want, args)

    def test_standby_stops_the_fan_below_90_degrees(self):
        # (PWM, kept speed) -> (kept speed, limit): only a fan that runs with a speed kept waits for 75.
        cases = {(0x33, 0): (0x33, 90), (0xFF, 0): (0xFF, 90), (0, 0): (0, 90), (0, 0x33): (0x33, 90),
                 (0xFF, 0x33): (0x33, 75), (0x20, 0x33): (0x33, 75)}
        for t in range(256):
            for t2 in (0, 255):
                for manual in (0, 0xA5):
                    for acpi in (0, 0x80):
                        for (pwm, speed), (kept, limit) in cases.items():
                            args = (t, t2, 0x5A, 1, manual, acpi, pwm, speed)
                            want = self.fans(self.stock, *args) | {0x1804: 255 * (t >= limit), 0x04B9: kept}
                            self.assertEqual(self.fans(self.mod, *args), want, args)

    def test_emergency_sequence_and_speed_after_standby(self):
        hot = [(0x5A, 95, 0xFF), (0x5A, 80, 0xFF), (0x5A, 75, 0xFF), (0x5A, 74, 0), (0x5A, 89, 0), (0x5A, 90, 0xFF)]
        for manual, t, back in ((0xA5, 40, 0x66), (0, 40, 0x4D), (0, 80, 0xFF)):
            for standby in ([(0x5A, t, 0)] * 2, [(0x5A, 85, 0), *hot], hot):
                now = {0x1804: 0x66, 0x04B9: 0}
                for flag, degrees, want in ((0, t, back), *standby, (0, t, back), (0, t, back)):
                    now = self.fans(self.mod, degrees, flag=flag, manual=manual, pwm=now[0x1804], speed=now[0x04B9])
                    self.assertEqual(now[0x1804], want, (manual, t, flag, degrees))
                self.assertEqual(now[0x04B9], 0)

    def test_loader_probe_byte(self):
        """The loader tells the images apart by 04B9h, which only the modified one writes in standby."""
        for flag, kept in ((0x5A, 0x33), (0, 0)):
            self.assertEqual(self.fans(self.mod, 41, flag=flag)[0x04B9], kept)
            self.assertEqual(self.fans(self.stock, 41, flag=flag)[0x04B9], 0)

    def test_flag_does_not_survive_power_off_or_reset(self):
        for state in set(range(256)) - {1}:
            got = self.fans(self.mod, 80, flag=0x5A, state=state)
            self.assertEqual((got[0x04B0], got[0x1804]), (0, 0), state)
        # C462h: the replaced call (FB7Ch, stubbed with RET here) is still made, with R7 untouched.
        self.assertEqual(self.mod[0xFB7C:0xFBE0], self.stock[0xFB7C:0xFBE0])
        self.assertEqual(build_ec_sleepfan.RESET.hex(), "e49004b0f002fb7c")
        old, new = (run_8051(code[:0xFB7C] + b"\x22" + code[0xFB7D:], 0xC462, {0x00D0: 0xFF, 0x04B0: 0x5A})
                    for code in (self.stock, self.mod))
        self.assertEqual((old, new), ({0x00D0: 0x7F, 0x04B0: 0x5A}, {0x00D0: 0x7F, 0x04B0: 0}))
        self.assertEqual(self.fans(self.mod, 80, flag=new[0x04B0])[0x1804], 0xFF)

    def test_fifth_image_is_reproduced(self):
        self.assertEqual(sha256(self.fifth).hexdigest(), "4602c84cc67f1f9ae9f457a03c7c9916d4cdc4be7da74375bc5107a47e9230fa")

    def test_refuses_other_input(self):
        for bad in (self.mod, self.stock[:-1], bytes(0x20000)):
            with self.assertRaises(ValueError):
                build_ec_sleepfan.build(bad)


class AFUScriptTests(unittest.TestCase):
    def test_flash_script_checks_before_it_writes(self):
        raw = (stock.ROOT / "tools/afu_flash.bat").read_bytes()
        self.assertEqual(raw.count(b"\n"), raw.count(b"\r\n"))
        text = raw.decode("ascii").replace("\r", "")
        self.assertEqual(set(re.findall(r"(?:goto |call :)(\w+)", text)), set(re.findall(r"^:(\w+)", text, re.M)))
        for name in ("WANT", "ORIG"):
            self.assertRegex(text, rf'set "{name}=(NONE|[0-9a-f]{{64}})"')
            self.assertLess(text.index(f'"%{name}%"=="NONE"'), text.index("AFUWINx64.exe bios-mod.rom"))
        runs = re.findall(r"^AFUWINx64\.exe (.*)$", text, re.M)
        self.assertEqual(runs, ["bios-mod.rom /D", "bios-mod.rom /p", "%NEW% /O"])
        self.assertLess(text.index('"%OK%"=="FLASH"'), text.index("bios-mod.rom /p"))
        # The read-back may only ignore what the machine rewrites by itself.
        skip = re.compile("|".join(re.findall(r'/c:"(\^0[^"]+)"', text)))
        ignored = {page for page in range(0x2000) if skip.match(f"{page << 12:08X}")}
        machine = (0xC1, 0x121), (0x525, 0x526), (0x537, 0x577), (0x19C0, 0x1A00)
        self.assertEqual(ignored, {page for a, b in machine for page in range(a, b)})

    def test_verify_script_never_writes(self):
        text = (stock.ROOT / "tools/afu_verify.bat").read_text("ascii")
        self.assertEqual(re.findall(r"^AFUWINx64\.exe (.*)$", text, re.M), ['"%ROM%" /D'])


class LinuxSleepScriptTests(unittest.TestCase):
    """The script on a fake /sys. A hang is a START that a different boot finds without a BACK."""

    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.tmp = Path(folder.name)
        for name in ("power", "class/dmi/id", "devices/pci0000:00/0000:00:01.2/0000:01:00.0", "firmware/acpi/tables",
                     "bus/platform/drivers/amd_pmc/AMDI0009:00", "power/suspend_stats", "kernel/debug/ec/ec0", "bin", "log"):
            (self.tmp / name).mkdir(parents=True)
        (self.tmp / "kernel/debug/ec/ec0/io").write_bytes(bytes(range(256)))
        for name, text in {"power/state": "freeze mem", "power/pm_test": "[none] core processors platform devices freezer",
                           "power/pm_debug_messages": "0", "power/pm_print_times": "0", "power/suspend_stats/last_hw_sleep": "25000000",
                           "devices/pci0000:00/0000:00:01.2/0000:01:00.0/d3cold_allowed": "1", "bus/platform/drivers/amd_pmc/unbind": "-", "class/dmi/id/board_name": "AS01",
                           "firmware/acpi/tables/SSDT5": "pM493M492", "firmware/acpi/tables/MSDM": "secret"}.items():
            (self.tmp / name).write_text(text + "\n")
        for tool in ("rtcwake", "dmesg", "journalctl", "lspci", "efibootmgr", "sync", "modprobe"):
            (self.tmp / "bin" / tool).write_text(f"#!/bin/sh\necho {tool} \"$@\"\n")
            (self.tmp / "bin" / tool).chmod(0o755)
        # date runs once at the start, just before the sleep and three times just after it: note the settings each time
        (self.tmp / "bin/date").write_text('#!/bin/sh\ncat "$SYS"/power/pm_test "$SYS"/bus/platform/drivers/amd_pmc/unbind '
                                           '"$SYS"/devices/pci0000:00/0000:00:01.2/0000:01:00.0/d3cold_allowed | tr "\\n" " " >> "$SYS/seen"\n'
                                           'echo >> "$SYS/seen"\n/bin/date "$@"\n')
        (self.tmp / "bin/date").chmod(0o755)

    def start(self, *args, boot="b"):
        (self.tmp / "seen").write_text("")
        return run(["bash", stock.TOOLS / "linux_sleep.sh", *args], capture_output=True, text=True, cwd=self.tmp, timeout=30,
                   stdin=DEVNULL, env={"PATH": f"{self.tmp / 'bin'}:/usr/bin:/bin", "SYS": str(self.tmp),
                                       "LOG": str(self.tmp / "log"), "WAIT": "0", "BOOT": boot})

    def steps(self, text=None):
        path = self.tmp / "log/steps.txt"
        if text is not None:
            path.write_text("".join(f"2026-12-28 08:00:00 {line}\n" for line in text))
        return re.findall(r" START (.*?),", path.read_text())

    def test_all_pass(self):
        out = self.start()
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(self.steps(), ["1 drivers", "2 firmware", "3 clock", "4 key"])
        self.assertEqual([line.split()[0] for line in (self.tmp / "seen").read_text().splitlines()
                          if line.split()[0] in ("devices", "platform")], ["devices"] * 4 + ["platform"] * 4)
        self.assertIn("rtcwake -m freeze -s 30", out.stdout)
        ec = re.findall(r" EC (.*?) \(.*: +([\d ]+)$", (self.tmp / "log/steps.txt").read_text(), re.M)
        self.assertEqual([name for name, _ in ec], ["at start", "after 1 drivers", "after 2 firmware", "after 3 clock", "after 4 key"])
        self.assertEqual({tuple(map(int, text.split())) for _, text in ec}, {tuple(range(0xB0, 0xBA))})
        self.assertEqual((self.tmp / "power/pm_test").read_text(), "none\n")
        self.assertIn("heartbeat fix: NOT active", out.stdout)

    def test_goes_on_after_the_first_script(self):
        """The log that the first version of the script left on the real machine."""
        done = ["START 1 drivers, kernel 7", "BACK 1 drivers", "ALIVE 1 drivers, 15 s later", "START 4 key, kernel 7"]
        self.steps(done)
        self.start()
        self.assertEqual(self.steps()[2:], ["2 firmware", "3 clock"] + ["4 key ports"] * 3)

    def test_after_a_hang(self):
        def fates(*names):
            return [line for name in names for line in
                    ([f"START {name[1:]}, boot a, x"] + ([] if name[0] == "-" else [f"BACK {name[1:]}"]))]

        ports, shallow = (["3 clock " + how] * 3 + ["4 key " + how] for how in ("ports", "shallow"))
        until3 = ("+1 drivers", "+2 firmware", "-3 clock")   # what the real machine did on 2026-12-28
        for before, expected in (
                (until3, ports),
                (until3 + ("+3 clock ports", "-3 clock ports"), shallow),
                (until3 + ("+3 clock ports",) * 3 + ("-4 key ports",), shallow),
                (until3 + ("-3 clock ports", "-3 clock shallow"), []),
                (("+1 drivers", "+2 firmware", "+3 clock", "-4 key"), ["4 key ports"] * 3)):
            # the restart after the hang
            (self.tmp / "bus/platform/drivers/amd_pmc/unbind").write_text("-\n")
            (self.tmp / "devices/pci0000:00/0000:00:01.2/0000:01:00.0/d3cold_allowed").write_text("1\n")
            self.steps(fates(*before))
            out = self.start()
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertEqual(self.steps()[len(before):], expected, before)
            seen = [line.split()[1:] for line in (self.tmp / "seen").read_text().splitlines()]
            if expected:   # what was set just before the first sleep: amd_pmc, then the device behind the port
                self.assertEqual(seen[1][-2:], ["-", "0"] if "ports" in expected[0] else ["AMDI0009:00", "1"])

    def test_same_boot_is_no_hang(self):
        self.steps(["START 1 drivers, boot b, x"])
        self.start()
        self.assertEqual(self.steps(), ["1 drivers", "2 firmware", "3 clock", "4 key"])

    def test_refused_sleep_does_not_count(self):
        (self.tmp / "bin/rtcwake").write_text("#!/bin/sh\nexit 1\n")
        for _ in range(2):
            self.assertNotEqual(self.start().returncode, 0)
        self.assertEqual(self.steps(), ["1 drivers", "2 firmware", "3 clock", "3 clock"])
        self.assertNotIn("BACK 3", (self.tmp / "log/steps.txt").read_text())

    def test_log(self):
        (self.tmp / "firmware/acpi/tables/SSDT5").write_bytes(b"p\0M492\xA3\xA3\xA3")
        out = self.start("log")
        self.assertIn("heartbeat fix: active", out.stdout)
        self.assertEqual(self.steps(), [])
        with tarfile.open(next(self.tmp.glob("as01-sleep-*.tar.gz"))) as tar:
            names = [Path(name).name for name in tar.getnames()]
        self.assertIn("SSDT5", names)
        self.assertNotIn("MSDM", names)

    def test_wrong_machine(self):
        (self.tmp / "class/dmi/id/board_name").write_text("X\n")
        self.assertNotEqual(self.start().returncode, 0)
        self.assertFalse((self.tmp / "log/steps.txt").exists())


class InstallerTests(unittest.TestCase):
    FOLDER = stock.TOOLS / "acpifix"

    def test_linux_script(self):
        run(["sh", "-n", self.FOLDER / "install_linux.sh"], check=True)
        text = (self.FOLDER / "install_linux.sh").read_text("ascii")
        # The vendor shell and flash tool must never get a signature that Secure Boot accepts.
        self.assertEqual(set(re.findall(r"^\s*for f in (.*?); do s?b?", text, re.M)), {"loader memtest"})
        self.assertLess(text.index("exit 2"), text.index("efibootmgr -q -c"))

    def test_build_signs_two_files(self):
        text = (self.FOLDER / "build.sh").read_text("ascii")
        self.assertEqual(re.findall(r"^ *for f in (.*); do$", text, re.M), ["EFI/BOOT/BOOTX64.EFI EFI/AS01/memtest.efi"])
        self.assertEqual(text.count("osslsigncode sign"), 1)
        self.assertLess(text.index("osslsigncode sign"), text.index("> SHA256SUMS"))

    def test_windows_script(self):
        raw = (self.FOLDER / "install_windows.bat").read_bytes()
        self.assertEqual(raw.count(b"\n"), raw.count(b"\r\n"))
        text = raw.decode("ascii")
        self.assertEqual(text.count("Set-AuthenticodeSignature"), 1)
        self.assertIn("@(@('EFI\\BOOT\\BOOTX64.EFI', 'loader'), @('EFI\\AS01\\memtest.efi', 'memtest'))", text)
        self.assertIn("-KeyExportPolicy NonExportable", text)


if __name__ == "__main__":
    unittest.main()
