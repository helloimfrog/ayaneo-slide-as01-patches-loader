"""Offline regression tests. Only edit in-memory copies and temporary files."""
from contextlib import redirect_stdout
from hashlib import sha256
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import ec8051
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


if __name__ == "__main__":
    unittest.main()
