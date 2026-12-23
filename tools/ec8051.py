#!/usr/bin/env python3
"""Disassembler / analysis helper for the AYANEO Slide ITE EC image (banked 8051, Keil BL51).

  ec8051.py EC.bin dis  [bank:]addr [count]   disassemble (bank only matters for addr >= 0x8000)
  ec8051.py EC.bin func [bank:]addr           follow direct branches, including tail jumps
  ec8051.py EC.bin xref ADDR                  code that loads DPTR with ADDR (XDATA/CODE address), then
                                              raw byte matches outside the code reached by this tool
  ec8051.py EC.bin calls [bank:]addr          direct calls and long/page jumps, resolving thunks
  ec8051.py EC.bin split OUTDIR               write bank0.bin/bank1.bin for REA/Ghidra (analysis only!)
  ec8051.py EC.bin check                      layout only, not image integrity or flash safety

File layout: 0x00000-0x07FFF common, 0x08000-0x0FFFF bank 0, 0x10000-0x17FFF bank 1 (both at CODE 0x8000).
"""
import os
import sys

SWITCH = {0x3000: 0, 0x3014: 1, 0x3028: 2, 0x303C: 3}  # Keil ?B_SWITCHn, selects P1.0-P1.2
THUNKS = (0x3050, 0x361D)
ISR = (0x06CA, 0x084A)  # 16-bit handler addresses, indexed by XDATA 0x1110 at 0x0610-0x0627
CCASE = 0x4416  # Keil ?C?CCASE: inline table follows the LCALL
CCASE_BODY = bytes.fromhex(
    "d083 d082 f8 e4 93 7012 7401 93 700d a3 a3 93 f8 7401 93 "
    "f582 8883 e4 73 7402 93 68 60ef a3 a3 a3 80df"
)
FREE = 0x5000   # scratch space only in split images
FREE_END = 0x7F00

MN = {}
def _t():
    ari = {2: "ADD A", 3: "ADDC A", 4: "ORL A", 5: "ANL A", 6: "XRL A", 9: "SUBB A"}
    for h, m in ari.items():
        MN[h << 4 | 4] = (2, m + ",#%i"); MN[h << 4 | 5] = (2, m + ",%d")
    for h, m in {**ari, 0: "INC", 1: "DEC", 0xC: "XCH A", 0xE: "MOV A"}.items():
        sep = " " if h < 2 else ","
        for r in range(8): MN[h << 4 | 8 + r] = (1, f"{m}{sep}R{r}")
        for r in (0, 1): MN[h << 4 | 6 + r] = (1, f"{m}{sep}@R{r}")
    for h, m in {4: "ORL", 5: "ANL", 6: "XRL"}.items():
        MN[h << 4 | 2] = (2, m + " %d,A"); MN[h << 4 | 3] = (3, m + " %d,#%i")
    for r in range(10):
        n, lo = (f"@R{r}", 6 + r) if r < 2 else (f"R{r-2}", 6 + r)
        MN[0x70 | lo] = (2, f"MOV {n},#%i"); MN[0x80 | lo] = (2, f"MOV %d,{n}")
        MN[0xA0 | lo] = (2, f"MOV {n},%d"); MN[0xB0 | lo] = (3, f"CJNE {n},#%i,%r")
        MN[0xF0 | lo] = (1, f"MOV {n},A")
        if r > 1: MN[0xD0 | lo] = (2, f"DJNZ {n},%r")
    for h in range(16): MN[h << 4 | 1] = (2, ("ACALL %p" if h & 1 else "AJMP %p"))
    MN.update({0x00: (1, "NOP"), 0x02: (3, "LJMP %l"), 0x12: (3, "LCALL %l"), 0x03: (1, "RR A"), 0x13: (1, "RRC A"),
        0x23: (1, "RL A"), 0x33: (1, "RLC A"), 0x04: (1, "INC A"), 0x14: (1, "DEC A"), 0x05: (2, "INC %d"), 0x15: (2, "DEC %d"),
        0x10: (3, "JBC %b,%r"), 0x20: (3, "JB %b,%r"), 0x30: (3, "JNB %b,%r"), 0x22: (1, "RET"), 0x32: (1, "RETI"),
        0x40: (2, "JC %r"), 0x50: (2, "JNC %r"), 0x60: (2, "JZ %r"), 0x70: (2, "JNZ %r"), 0x80: (2, "SJMP %r"),
        0x72: (2, "ORL C,%b"), 0x82: (2, "ANL C,%b"), 0xA0: (2, "ORL C,/%b"), 0xB0: (2, "ANL C,/%b"), 0x73: (1, "JMP @A+DPTR"),
        0x74: (2, "MOV A,#%i"), 0x75: (3, "MOV %d,#%i"), 0x83: (1, "MOVC A,@A+PC"), 0x93: (1, "MOVC A,@A+DPTR"), 0x84: (1, "DIV AB"),
        0xA4: (1, "MUL AB"), 0x85: (3, "MOV %D"), 0x90: (3, "MOV DPTR,#%x"), 0x92: (2, "MOV %b,C"), 0xA2: (2, "MOV C,%b"),
        0xA3: (1, "INC DPTR"), 0xA5: (1, "DB A5h"), 0xB2: (2, "CPL %b"), 0xB3: (1, "CPL C"), 0xB4: (3, "CJNE A,#%i,%r"),
        0xB5: (3, "CJNE A,%d,%r"), 0xC0: (2, "PUSH %d"), 0xD0: (2, "POP %d"), 0xC2: (2, "CLR %b"), 0xD2: (2, "SETB %b"),
        0xC3: (1, "CLR C"), 0xD3: (1, "SETB C"), 0xC4: (1, "SWAP A"), 0xC5: (2, "XCH A,%d"), 0xD4: (1, "DA A"), 0xD5: (3, "DJNZ %d,%r"),
        0xD6: (1, "XCHD A,@R0"), 0xD7: (1, "XCHD A,@R1"), 0xE0: (1, "MOVX A,@DPTR"), 0xF0: (1, "MOVX @DPTR,A"),
        0xE2: (1, "MOVX A,@R0"), 0xE3: (1, "MOVX A,@R1"), 0xF2: (1, "MOVX @R0,A"), 0xF3: (1, "MOVX @R1,A"),
        0xE4: (1, "CLR A"), 0xF4: (1, "CPL A"), 0xE5: (2, "MOV A,%d"), 0xF5: (2, "MOV %d,A")})
_t()

SFR = {0x80: "P0", 0x81: "SP", 0x82: "DPL", 0x83: "DPH", 0x88: "TCON", 0x89: "TMOD", 0x8A: "TL0", 0x8B: "TL1", 0x8C: "TH0",
       0x8D: "TH1", 0x90: "P1", 0x98: "SCON", 0x99: "SBUF", 0xA8: "IE", 0xB8: "IP", 0xD0: "PSW", 0xE0: "ACC", 0xF0: "B"}
# ACPI EC RAM (XDATA 0x0400 + offset): names from the DSDT ECF2 field in the BIOS.
ECRAM = {0x07: "SHIP", 0x0C: "ECBY", 0x11: "KBCD", 0x1F: "RECV", 0x20: "RCMD", 0x21: "RCST", 0x22: "TESR", 0x2D: "USBP",
         0x2E: "PCIP", 0x2F: "MSIP", 0x4B: "FNS1", 0x4F: "FNS2", 0x62: "TSR2", 0x63: "TSI/HYST", 0x64: "TSHT", 0x65: "TSLT",
         0x66: "TSSR", 0x67: "CHGR", 0x6A: "TBAT", 0x72: "TSR1", 0x73: "TSR3", 0x74: "TS4H", 0x75: "TS4L", 0x7F: "LSTE",
         0x80: "ECWR", 0x84: "B1DC", 0x86: "B1FV", 0x88: "B1FC", 0x8C: "B1ST", 0x8D: "B1CR", 0x8F: "B1RC", 0x91: "B1VT",
         0x93: "BPCN", 0xC0: "VER1", 0xC1: "VER2", 0xCF: "STAS", 0xEE: "CHSH", 0xEF: "BALT", 0xF0: "KBFG", 0xF1: "SYSK",
         0xF2: "DIEL", 0xF3: "DIEH"}


class EC:
    def __init__(self, data):
        if len(data) != 0x20000:
            raise ValueError("expected a 128 KiB image")
        if not data.startswith(b"UUITE EC", 0x4E):
            raise ValueError("missing ITE EC header at 0x4E")
        if not data.startswith(CCASE_BODY, CCASE):
            raise ValueError("unexpected Keil switch routine at 0x4416")
        for addr, bank in SWITCH.items():
            # CLR/SETB P1.0..2 followed by RET. The thunk map depends on these bits.
            select = bytes([0xD2 if bank & 1 else 0xC2, 0x90,
                            0xD2 if bank & 2 else 0xC2, 0x91, 0xC2, 0x92, 0x22])
            if not data.startswith(select, addr + 13):
                raise ValueError(f"unexpected bank selector at {addr:#x}")
        # MOV DPTR,#ISR / LCALL ?C?IMUL ... LCALL ?C?ICALL: walk() cannot follow this dispatch.
        if not data.startswith(bytes([0x90, ISR[0] >> 8, ISR[0] & 255]), 0x617) or \
                not data.startswith(b"\x12\x44\x3c", 0x627):
            raise ValueError("unexpected interrupt dispatch at 0x617")
        self.isr = {data[a] << 8 | data[a + 1] for a in range(*ISR, 2)}
        self.d = data
        self.thunk = {}
        a = THUNKS[0]
        while a < THUNKS[1]:  # MOV DPTR,#target / AJMP ?B_SWITCHn
            if data[a] != 0x90 or data[a + 3] & 0x1F != 1:
                raise ValueError(f"bad thunk at {a:#x}")
            sw = (a + 5) & 0xF800 | data[a + 3] >> 5 << 8 | data[a + 4]
            if sw not in SWITCH or SWITCH[sw] > 1 or data[a + 1] < 0x80:
                raise ValueError(f"unsupported thunk target at {a:#x}")
            self.thunk[a] = (SWITCH[sw], data[a + 1] << 8 | data[a + 2])
            a += 5

    def off(self, bank, a):
        if bank not in (0, 1) or not 0 <= a <= 0xFFFF:
            raise ValueError(f"unsupported bank or CODE address: {bank}:{a:X}")
        return a if a < 0x8000 else a + 0x8000 * bank

    def code(self, bank, pc, n):
        """Read in CODE space. Never take operands from the next physical bank."""
        start = self.off(bank, pc)
        end = self.off(bank, pc + n - 1)
        if end - start != n - 1:
            return self.d[start:0x8000] + self.d[self.off(bank, 0x8000):end + 1]
        return self.d[start:end + 1]

    def resolve(self, bank, a):
        return self.thunk.get(a, (bank if a >= 0x8000 else 0, a))

    def ins(self, bank, pc):
        """-> (length, text, target or None, opcode)"""
        n, f = MN[self.d[self.off(bank, pc)]]
        b = self.code(bank, pc, n)
        nxt = pc + n; tgt = None; args = list(b[1:n]); out = ""; i = 0
        if b[0] == 0x85: return n, f"MOV {self.dr(b[2])},{self.dr(b[1])}", None, b[0]  # source is encoded first
        while i < len(f):
            if f[i] != "%": out += f[i]; i += 1; continue
            k = f[i + 1]; i += 2
            if k == "i": out += "%02Xh" % args.pop(0)
            elif k == "d": out += self.dr(args.pop(0))
            elif k == "b":
                v = args.pop(0); base = 0x20 + (v >> 3) if v < 0x80 else v & 0xF8; out += f"{self.dr(base)}.{v & 7}"
            elif k == "r":
                v = args.pop(0); tgt = (nxt + (v - 256 if v > 127 else v)) & 0xFFFF; out += "%04Xh" % tgt
            elif k == "p": tgt = nxt & 0xF800 | b[0] >> 5 << 8 | args.pop(0); out += self.nm(bank, tgt)
            elif k == "l": tgt = args[0] << 8 | args[1]; out += self.nm(bank, tgt)
            elif k == "x":
                v = args[0] << 8 | args[1]; out += "%04Xh" % v
                if v >> 8 == 4: out += " ; ECRAM[%02Xh] %s" % (v & 255, ECRAM.get(v & 255, ""))
        return n, out, tgt, b[0]

    @staticmethod
    def dr(v): return SFR.get(v, "%02Xh" % v)

    def nm(self, bank, t):
        if t in self.thunk: return "%04Xh -> bank%d:%04Xh" % (t, *self.thunk[t])
        return "%04Xh" % t + (" ?C?CCASE" if t == CCASE else "")

    def table(self, bank, a):
        """Keil CCASE table: {addr16, value8}*, 0000, default16 -> (cases, default, end)"""
        cases = []; rd = lambda x: self.d[self.off(bank, x)]
        while rd(a) or rd(a + 1): cases.append((rd(a + 2), rd(a) << 8 | rd(a + 1))); a += 3
        return cases, rd(a + 2) << 8 | rd(a + 3), a + 4

    def walk(self, bank, start):
        """Recursive descent over one function -> {pc: (len, text)}, call targets"""
        seen = {}; calls = []; todo = [start]
        while todo:
            pc = todo.pop()
            while pc not in seen:
                n, txt, t, op = self.ins(bank, pc); seen[pc] = (n, txt)
                if op == 0x12 or op & 0x1F == 0x11:
                    calls.append((pc, self.resolve(bank, t)))
                    if t == CCASE:
                        cs, dflt, _ = self.table(bank, pc + n)
                        seen[pc] = (n, txt + "  " + " ".join("%02X:%04X" % c for c in cs) + " default:%04X" % dflt)
                        todo += [c[1] for c in cs] + [dflt]; break
                elif op == 0x02 or op & 0x1F == 0x01:
                    if self.resolve(bank, t)[1] != t: calls.append((pc, self.resolve(bank, t))); break
                    calls.append((pc, (bank if t >= 0x8000 else 0, t))); todo.append(t); break
                elif op == 0x80: todo.append(t); break
                elif op in (0x22, 0x32, 0x73): break
                elif t is not None: todo.append(t)
                pc += n
        return seen, calls

    def functions(self):
        """All functions reachable from vectors, interrupt table and thunks -> {(bank, addr): (body, calls)}"""
        # LCALL to ?C?CCASE is the library, not a function to follow.
        todo = [(0, 0)] + [(0, v) for v in (3, 0xB, 0x13, 0x1B, 0x23, 0x2B)]
        todo += [(0, a) for a in sorted(self.isr)] + list(self.thunk.values()); fn = {}
        while todo:
            k = todo.pop()
            if k in fn or k[1] == CCASE or k[0] > 1: continue
            fn[k] = self.walk(*k); todo += [c[1] for c in fn[k][1]]
        return fn

    def covered(self, fn):
        """File offsets of every byte decoded as code."""
        return {self.off(b, pc + i) for (b, _), (body, _) in fn.items() for pc in body for i in range(body[pc][0])}

    def split(self, bank):
        """64 KiB analysis view: resolved thunks and expanded switch tables. NEVER flash this."""
        im = bytearray(self.d[:0x8000] + self.code(bank, 0x8000, 0x8000)); p = FREE
        functions = self.functions()
        for a, (b, t) in self.thunk.items():
            if b == bank: im[a:a + 5] = bytes([2, t >> 8, t & 255, 0, 0])
        for (b, a), (body, _) in sorted(functions.items()):
            if a >= 0x8000 and b != bank: continue
            for pc in body:
                if im[pc] == 0x12 and im[pc + 1] << 8 | im[pc + 2] == CCASE:
                    cs, dflt, _ = self.table(bank, pc + 3); im[pc:pc + 3] = bytes([2, p >> 8, p & 255])
                    for v, t in cs: im[p:p + 6] = bytes([0xB4, v, 3, 2, t >> 8, t & 255]); p += 6
                    im[p:p + 3] = bytes([2, dflt >> 8, dflt & 255]); p += 3
        # Seed function: calls every known entry so auto-analysis reaches it from address 0.
        seed = p
        for b, a in sorted(functions):
            if a < 0x8000 or b == bank:
                if a: im[p:p + 3] = bytes([0x12, a >> 8, a & 255]); p += 3
        if p >= FREE_END or self.d[FREE:p+1] != b"\xff" * (p + 1 - FREE):
            raise ValueError("split would overwrite occupied or reserved CODE space")
        im[p] = 0x22; im[0:3] = bytes([2, seed >> 8, seed & 255])
        return bytes(im)


def parse(s):
    b, _, a = s.rpartition(":")
    bank, addr = int(b or 0), int(a, 16)
    if bank not in (0, 1) or not 0 <= addr <= 0xFFFF:
        raise ValueError(f"unsupported bank or address: {s}")
    return bank, addr


def main(argv):
    if len(argv) < 3: sys.exit(__doc__)
    cmd, args = argv[2], argv[3:]
    if len(args) not in {"check": (0,), "dis": (1, 2)}.get(cmd, (1,)):
        sys.exit(__doc__)
    with open(argv[1], "rb") as file:
        ec = EC(file.read())
    if cmd == "dis":
        b, pc = parse(args[0])
        for _ in range(int(args[1]) if len(args) > 1 else 40):
            n, t, _, _ = ec.ins(b, pc); print("%d:%04X  %-8s %s" % (b, pc, ec.code(b, pc, n).hex(), t)); pc += n
    elif cmd == "func":
        b, a = parse(args[0]); body, _ = ec.walk(b, a)
        for pc in sorted(body): print("%d:%04X  %-8s %s" % (b, pc, ec.code(b, pc, body[pc][0]).hex(), body[pc][1]))
    elif cmd in ("xref", "calls"):
        fn = ec.functions(); want = parse(args[0])
        if cmd == "calls" and want[1] < 0x8000:
            want = (0, want[1])
        for (b, a), (body, calls) in sorted(fn.items()):
            if cmd == "calls": hit = [pc for pc, t in calls if t == want]
            else: hit = [pc for pc, (_, t) in body.items() if t.startswith("MOV DPTR,#%04Xh" % want[1])]
            for pc in sorted(hit): print("func %d:%04X  at %04X" % (b, a, pc))
        if cmd == "xref":
            cov = ec.covered(fn); at = -1; load = bytes([0x90, want[1] >> 8, want[1] & 255])
            while (at := ec.d.find(load, at + 1)) >= 0:
                if at not in cov: print("unreached bytes  file offset %05X" % at)
    elif cmd == "split":
        images = [ec.split(b) for b in (0, 1)]
        paths = [os.path.join(args[0], f"bank{b}.bin") for b in (0, 1)]
        if any(os.path.lexists(path) for path in paths):
            raise ValueError("split needs unused bank0.bin and bank1.bin paths")
        os.makedirs(args[0], exist_ok=True)
        for path, image in zip(paths, images):
            with open(path, "xb") as file:
                file.write(image)
        print("Analysis views only. NEVER flash bank0.bin or bank1.bin.")
    elif cmd == "check":
        fn = ec.functions(); cov = ec.covered(fn)
        # A wrong bank mapping makes calls land in erased flash. (A single FFh is a valid MOV R7,A.)
        bad = [(b, hex(a)) for (b, a) in fn
               if a <= 0xFFF8 and ec.code(b, a, 8) == b"\xff" * 8]
        if bad:
            raise ValueError(f"entries in erased flash: {bad}")
        print("layout only: %d entries, %d code bytes, %d non-FF bytes" % (len(fn), len(cov), sum(x != 255 for x in ec.d)))
    else: sys.exit(__doc__)


if __name__ == "__main__":
    try:
        main(sys.argv)
    except (OSError, ValueError) as exc:
        sys.exit(f"STOP: {exc}")
