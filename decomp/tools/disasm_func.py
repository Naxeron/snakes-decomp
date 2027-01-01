#!/usr/bin/env python3
"""Clean ARMv4T annotated disassembler for Snakes (6r45_1.app) decompilation."""
import json
import os
import struct
import sys

DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(DECOMP_ROOT)
sys.path.insert(0, os.path.join(ROOT, "refs", "ngage-toolchain", "python"))
sys.path.insert(0, os.path.join(DECOMP_ROOT, "recomp"))

from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM
from ngage import e32image
import arm2c


def load_context():
    app_path = os.path.join(ROOT, "apps", "6r45_1", "6r45_1.app")
    imp_path = os.path.join(ROOT, "analysis", "6r45_1_imports.tsv")
    buf = open(app_path, "rb").read()
    img = e32image.parse(buf)
    h = img["header"]
    code = img["code"]
    base = h["code_base"]
    text_size = h["text_size"]
    relocs = set(off for off, _ in img["code_relocs"])
    stub_to_idx, iat_meta = arm2c.load_stubs(imp_path, code, base, text_size)
    switch_tables, table_words, case_targets = arm2c.find_switch_tables(code, base, relocs)
    funcs, cfgs = arm2c.discover_functions(code, base, h, relocs, stub_to_idx, switch_tables, table_words, case_targets)
    arch = json.load(open(os.path.join(ROOT, "analysis", "arch_map.json")))
    return code, base, relocs, stub_to_idx, iat_meta, switch_tables, funcs, cfgs, arch


def read_str_at(code, base, addr):
    if addr < 0x10095500 or addr >= base + len(code):
        return None
    off = addr - base
    # Check UTF-16LE TLitC (len32 + utf16) or raw UTF-16LE
    if off + 8 <= len(code):
        l32, = struct.unpack_from("<I", code, off)
        if 1 <= l32 <= 128 and off + 4 + l32 * 2 <= len(code):
            raw = code[off + 4 : off + 4 + l32 * 2]
            if all(raw[i + 1] == 0 and 32 <= raw[i] < 127 for i in range(0, len(raw), 2)):
                return f'L"{raw.decode("utf-16le")}"'
    # Raw ASCII
    end = code.find(b"\x00", off, min(off + 120, len(code)))
    if end > off + 2:
        raw = code[off:end]
        if all(32 <= b < 127 or b in (9, 10, 13) for b in raw):
            return f'"{raw.decode("ascii")}"'
    return None


def disasm_func(ctx, vma):
    code, base, relocs, stub_to_idx, iat_meta, switch_tables, funcs, cfgs, arch = ctx
    md = Cs(CS_ARCH_ARM, CS_MODE_ARM)
    if vma not in cfgs:
        print(f"Function {vma:#010x} not found!")
        return
    insns = cfgs[vma]
    info = arch["funcs"].get(hex(vma), {})
    # Find callers
    callers = [k for k, v in arch["funcs"].items() if hex(vma) in v["calls_int"]]
    print(f"==================== sub_{vma:08X} ({len(insns)} insns) ====================")
    print(f"Callers ({len(callers)}): {', '.join(callers[:12])}{' ...' if len(callers) > 12 else ''}")
    if info.get("strings"):
        print(f"Strings: {info['strings'][:8]}")
    if info.get("vtbls"):
        print(f"Vtables: {info['vtbls']}")

    for pc in insns:
        off = pc - base
        w, = struct.unpack_from("<I", code, off)
        dis = list(md.disasm(code[off : off + 4], pc))
        if dis:
            ins = dis[0]
            mnem, ops = ins.mnemonic, ins.op_str
        else:
            mnem, ops = ".word", f"0x{w:08x}"

        note = ""
        # BL / B target annotation
        if (w & 0x0E000000) == 0x0A000000 and (w >> 28) != 0xF:
            tgt = arm2c.branch_target(pc, w)
            if tgt in stub_to_idx:
                ii = stub_to_idx[tgt]
                note = f"  ; IMP {iat_meta[ii][1]}::{iat_meta[ii][4]}"
            elif tgt in cfgs and tgt != vma:
                note = f"  ; sub_{tgt:08X}"
        # PC-relative LDR literal annotation
        elif (w & 0x0F7F0000) == 0x051F0000 and (w >> 28) != 0xF:
            u = (w >> 23) & 1
            imm12 = w & 0xFFF
            pool = pc + 8 + (imm12 if u else -imm12)
            poff = pool - base
            if 0 <= poff <= len(code) - 4:
                val, = struct.unpack_from("<I", code, poff)
                sval = struct.unpack_from("<i", code, poff)[0]
                fval = struct.unpack_from("<f", code, poff)[0]
                s = read_str_at(code, base, val)
                if s:
                    note = f"  ; = {val:#010x} {s}"
                elif 0x1009B000 <= val < base + len(code):
                    note = f"  ; = {val:#010x} (VTABLE)"
                elif -1000000 <= sval <= 1000000:
                    note = f"  ; = {val:#010x} ({sval}, fp12={sval/4096.0:.4f})"
                else:
                    note = f"  ; = {val:#010x} (i={sval}, f={fval:.4g})"
        elif pc in switch_tables:
            rm, def_vma, cases = switch_tables[pc]
            note = f"  ; SWITCH(r{rm}, {len(cases)} cases, def={def_vma:#x})"

        print(f"  {pc:08X}: {mnem:8s} {ops}{note}")


def main():
    ctx = load_context()
    for arg in sys.argv[1:]:
        if "-" in arg:
            a, b = arg.split("-")
            lo, hi = int(a, 16), int(b, 16)
            for f in ctx[6]:
                if lo <= f <= hi:
                    disasm_func(ctx, f)
        else:
            disasm_func(ctx, int(arg, 16))


if __name__ == "__main__":
    main()
