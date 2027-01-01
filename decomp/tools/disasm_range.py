#!/usr/bin/env python3
"""Disassemble ARM functions in a given address range with annotations."""
import json, struct, sys, os
DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(DECOMP_ROOT)
sys.path.insert(0, os.path.join(ROOT, "refs", "ngage-toolchain", "python"))
from ngage import e32image
from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM

os.chdir(ROOT)
img = e32image.parse(open("apps/6r45_1/6r45_1.app", "rb").read())
code = img["code"]
base = 0x10000000
arch = json.load(open("analysis/arch_map.json"))

# Load import stubs & names
stubs = {}
for line in open("analysis/6r45_1_stubs.tsv"):
    parts = line.rstrip("\n").split("\t")
    if len(parts) >= 4 and parts[0].startswith("0x"):
        stubs[int(parts[0], 16)] = f"{parts[1]}::{parts[3]}"

# Also load switch tables / func ranges from recomp/arm2c.py discovery?
# Simpler: disassemble each func in arch_map.json from addr to addr+size (skipping literal pools after unconditional branches? No, decode linearly and annotate LDR pc-rel!)
md = Cs(CS_ARCH_ARM, CS_MODE_ARM)

def disasm_range(lo, hi, out_path):
    funcs = []
    for k, v in sorted(arch["funcs"].items(), key=lambda kv: int(kv[0], 16)):
        a = int(k, 16)
        if lo <= a <= hi:
            funcs.append((a, v))
    out = []
    for a, v in funcs:
        sz = v["size"]
        callers = v.get("callers", [])
        strs = v.get("strings", [])
        out.append(f"==================== sub_{a:08X} ({sz//4} insns, {sz} bytes) ====================")
        if callers:
            out.append(f"Callers ({len(callers)}): {', '.join(callers[:12])}")
        if strs:
            out.append(f"Strings: {strs}")
        off = a - base
        end = off + sz
        pc = a
        while pc < a + sz:
            w, = struct.unpack_from("<I", code, pc - base)
            insns = list(md.disasm(code[pc-base:pc-base+4], pc))
            if insns:
                ins = insns[0]
                comment = ""
                # Annotate BL/B targets
                if ins.mnemonic in ("bl", "b") or ins.mnemonic.startswith("bl") or ins.mnemonic.startswith("b"):
                    if ins.op_str.startswith("#0x"):
                        tgt = int(ins.op_str[1:], 16)
                        if tgt in stubs:
                            comment = f"  ; IMP {stubs[tgt]}"
                        elif f"0x{tgt:08x}" in arch["funcs"]:
                            comment = f"  ; sub_{tgt:08X}"
                # Annotate PC-relative LDR
                if ins.mnemonic == "ldr" and "[pc" in ins.op_str:
                    # Decode ARM ldr Rd, [pc, #+/-imm]
                    u = (w >> 23) & 1
                    imm = w & 0xFFF
                    lit_addr = (pc + 8 + imm) if u else (pc + 8 - imm)
                    if base <= lit_addr < base + len(code) - 3:
                        val, = struct.unpack_from("<I", code, lit_addr - base)
                        sval = struct.unpack("<i", struct.pack("<I", val))[0]
                        comment = f"  ; = 0x{val:08x} ({sval}, fp12={sval/4096.0:.4f})"
                out.append(f"  {pc:08X}: {ins.mnemonic:<8s} {ins.op_str}{comment}")
            else:
                out.append(f"  {pc:08X}: .word    0x{w:08x}")
            pc += 4
    with open(out_path, "w") as f:
        f.write("\n".join(out) + "\n")
    print(f"Wrote {len(funcs)} funcs ({sum(v['size']//4 for _, v in funcs)} insns) -> {out_path}")

if __name__ == "__main__":
    lo = int(sys.argv[1], 16)
    hi = int(sys.argv[2], 16)
    disasm_range(lo, hi, sys.argv[3])
