#!/usr/bin/env python3
"""Map functions, import stubs, vtables, strings, and call-site density in 6r45_1.app and 6r45.app."""
import os
import re
import struct
import sys
from collections import Counter, defaultdict

DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(DECOMP_ROOT)
sys.path.insert(0, os.path.join(ROOT, "refs", "ngage-toolchain", "python"))

from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM
from ngage import e32image


def load_imports_tsv(path):
    """Return {iat_vma: (dll, ordinal, mangled, demangled)}."""
    m = {}
    with open(path, encoding="utf-8") as f:
        next(f)
        for line in f:
            iat_vma, iat_off, dll, ord_s, mangled, demangled = line.rstrip("\n").split("\t")
            m[int(iat_vma, 16)] = (dll, int(ord_s), mangled, demangled)
    return m


def analyze_app(app_path, imports_tsv, out_prefix):
    buf = open(app_path, "rb").read()
    img = e32image.parse(buf)
    h = img["header"]
    code = img["code"]
    code_base = h["code_base"]
    text_size = h["text_size"]
    code_size = h["code_size"]
    iat_map = load_imports_tsv(imports_tsv)

    print(f"\n================ BINARY MAP: {os.path.relpath(app_path, ROOT)} ================")
    exp_off = h["export_dir_offset"] - h["code_offset"]
    exports = list(struct.unpack_from(f"<{h['export_count']}I", code, exp_off))
    print(f"Entry point: {code_base + h['entry']:#010x} (off {h['entry']:#x})")
    print(f"Exports ({len(exports)}): {[hex(code_base + e) for e in exports]}")
    print(f"text_size={text_size:#x}, IAT={text_size:#x}..{text_size + 4*len(iat_map):#x}, code_size={code_size:#x}")

    # 1. Find all import stubs in .text!
    # EKA1 GCC 2.9x ARMI dlltool stub pattern (16 bytes):
    #   ldr ip, [pc, #4]    ; e59fc004
    #   ldr ip, [ip]        ; e59cc000
    #   bx  ip              ; e12fff1c
    #   .word <iat_vma>
    stub_to_imp = {}
    for off in range(0, text_size - 12, 4):
        w0, w1, w2, w3 = struct.unpack_from("<4I", code, off)
        if w0 == 0xE59FC004 and w1 == 0xE59CC000 and w2 == 0xE12FFF1C and w3 in iat_map:
            stub_to_imp[code_base + off] = iat_map[w3]
        elif w0 == 0xE59FC000 and w1 == 0xE59CF000 and w2 in iat_map:
            stub_to_imp[code_base + off] = iat_map[w2]
    print(f"Found {len(stub_to_imp)} import call stubs (expected ~{len(iat_map)})")
    if stub_to_imp:
        stub_addrs = sorted(stub_to_imp)
        print(f"  Import stub region: {stub_addrs[0]:#010x} .. {stub_addrs[-1]+12:#010x}")

    # 2. Scan all BL instructions in .text (excluding stub region) to discover functions + import call counts
    stub_min = min(stub_to_imp) if stub_to_imp else code_base + text_size
    bl_targets = Counter()
    imp_call_counts = Counter()
    dll_call_counts = Counter()
    for off in range(0, stub_min - code_base, 4):
        w = struct.unpack_from("<I", code, off)[0]
        # ARM BL: bits 27:24 == 0xB (cond != 0xF)
        if (w & 0x0F000000) == 0x0B000000 and (w >> 28) != 0xF:
            imm24 = w & 0x00FFFFFF
            if imm24 & 0x00800000:
                imm24 |= ~0x00FFFFFF
            target = (code_base + off + 8 + (imm24 << 2)) & 0xFFFFFFFF
            if code_base <= target < code_base + text_size:
                if target in stub_to_imp:
                    dll, ord_n, mangled, demangled = stub_to_imp[target]
                    imp_call_counts[(dll, ord_n, demangled)] += 1
                    dll_call_counts[dll] += 1
                else:
                    bl_targets[target] += 1

    # Also check relocations into code section -> function pointers & vtables!
    reloc_offs = sorted(off for off, _typ in img["code_relocs"])
    reloc_set = set(reloc_offs)

    # Detect vtable-like runs of relocated code pointers in .text/.rodata
    # GCC 2.9x ARM vtable layout:
    #   entry 0: (short delta=0, short idx=0) or 0, word ptr (or 8-byte slots: int16 delta, int16 index, uint32 fnptr!)
    # Let's check both 4-byte and 8-byte vtable entry patterns!
    # Wait: Symbian GCC 2.9x (arm-epoc-pe) uses traditional GCC vtable format (NOT thunk format? Or thunks? Let's detect!)
    stride8_tables = []
    stride4_tables = []
    visited = set()
    for off in reloc_offs:
        if off in visited:
            continue
        # Check 8-byte stride (classic GCC 2.9x: 4 bytes delta/pad + 4 bytes fnptr)
        run8 = []
        cur = off
        while cur in reloc_set:
            val = struct.unpack_from("<I", code, cur)[0]
            if not (code_base <= val < code_base + text_size):
                break
            run8.append((cur, val))
            cur += 8
        if len(run8) >= 3:
            for r_off, _ in run8:
                visited.add(r_off)
            stride8_tables.append(run8)
            continue
        # Check 4-byte stride (thunk vtables or fnptr tables)
        run4 = []
        cur = off
        while cur in reloc_set:
            val = struct.unpack_from("<I", code, cur)[0]
            if not (code_base <= val < code_base + text_size):
                break
            run4.append((cur, val))
            cur += 4
        if len(run4) >= 3:
            for r_off, _ in run4:
                visited.add(r_off)
            stride4_tables.append(run4)

    print(f"Unique internal BL targets (functions): {len(bl_targets)}")
    print(f"Candidate vtables (8-byte GCC2 slots, >=3 entries): {len(stride8_tables)}")
    print(f"Candidate pointer/vtable arrays (4-byte slots, >=3 entries): {len(stride4_tables)}")

    # Print vtables that contain imported Symbian methods (identifies class hierarchy!)
    vtable_fn_targets = set()
    named_vtables = []
    for kind, tables in [("8B", stride8_tables), ("4B", stride4_tables)]:
        for tbl in tables:
            start_vma = code_base + tbl[0][0]
            imp_hits = []
            local_fns = []
            for r_off, val in tbl:
                if val in stub_to_imp:
                    dll, ord_n, _m, dem = stub_to_imp[val]
                    imp_hits.append(f"{dll}:{dem}")
                else:
                    local_fns.append(val)
                    vtable_fn_targets.add(val)
            if imp_hits:
                # Extract base class names
                bases = Counter(s.split("::")[0].split(":")[-1] for s in imp_hits if "::" in s)
                named_vtables.append((start_vma, kind, len(tbl), len(local_fns), bases.most_common(3), imp_hits[:3]))

    print(f"\nIdentified C++ vtables with Symbian base methods ({len(named_vtables)}):")
    for vma, kind, total_slots, n_local, top_bases, sample in sorted(named_vtables):
        base_str = ", ".join(f"{b}({c})" for b, c in top_bases)
        print(f"  {vma:#010x} [{kind}] slots={total_slots:2d} overrides={n_local:2d}  bases=[{base_str}]")

    # Estimate total game functions (union of BL targets + vtable local fns + exports)
    all_funcs = set(bl_targets.keys()) | vtable_fn_targets | {code_base + e for e in exports}
    # Filter out literal pool / non-code? Check valid ARM instruction alignment
    print(f"\nTotal discovered internal function entry points: {len(all_funcs)}")

    print("\nTop DLLs by call-site count in .text:")
    for dll, cnt in dll_call_counts.most_common(35):
        print(f"  {dll:25s}: {cnt:5d} call sites")

    # Dump disassembly of export #1 (NewApplication) + entry point
    md = Cs(CS_ARCH_ARM, CS_MODE_ARM)
    for label, vma in [("Entry (_E32Dll)", code_base + h["entry"]), ("Export #1 (NewApplication)", code_base + exports[0])]:
        print(f"\n--- {label} @ {vma:#010x} ---")
        off = vma - code_base
        for ins in md.disasm(code[off:off + 96], vma):
            extra = ""
            if ins.mnemonic == "bl" and ins.op_str.startswith("#"):
                tgt = int(ins.op_str[1:], 16)
                if tgt in stub_to_imp:
                    extra = f"  ; {stub_to_imp[tgt][0]}::{stub_to_imp[tgt][3]}"
            print(f"  {ins.address:#010x}: {ins.mnemonic:8s} {ins.op_str}{extra}")
            if (ins.mnemonic == "ldmia" and "pc" in ins.op_str) or (ins.mnemonic == "mov" and ins.op_str.startswith("pc,")):
                break

    # Save full function & vtable report
    os.makedirs(os.path.dirname(out_prefix), exist_ok=True)
    with open(out_prefix + "_stubs.tsv", "w") as f:
        f.write("stub_vma\tdll\tordinal\tcalls\tdemangled\n")
        for svma in sorted(stub_to_imp):
            dll, ord_n, _m, dem = stub_to_imp[svma]
            f.write(f"{svma:#010x}\t{dll}\t{ord_n}\t{imp_call_counts[(dll, ord_n, dem)]}\t{dem}\n")

    with open(out_prefix + "_functions.tsv", "w") as f:
        f.write("func_vma\tbl_calls\tin_vtable\n")
        for fvma in sorted(all_funcs):
            f.write(f"{fvma:#010x}\t{bl_targets[fvma]}\t{int(fvma in vtable_fn_targets)}\n")

    # Find interesting ASCII and UTF-16LE strings in the image
    utf16_strs = []
    for m in re.finditer(rb"(?:[ -~]\x00){5,}", code):
        s = m.group().decode("utf-16le")
        utf16_strs.append((code_base + m.start(), s))
    ascii_strs = []
    for m in re.finditer(rb"[ -~]{5,}", code):
        s = m.group().decode("ascii")
        # skip noise from ARM instructions (like "0@...", etc.)
        if any(c.isalpha() for c in s):
            ascii_strs.append((code_base + m.start(), s))
    with open(out_prefix + "_strings.txt", "w", encoding="utf-8") as f:
        f.write("=== UTF-16LE STRINGS ===\n")
        for vma, s in utf16_strs:
            f.write(f"{vma:#010x}  {s}\n")
        f.write("\n=== ASCII STRINGS ===\n")
        for vma, s in ascii_strs:
            f.write(f"{vma:#010x}  {s}\n")
    print(f"Strings extracted: {len(utf16_strs)} UTF-16LE, {len(ascii_strs)} ASCII -> {os.path.relpath(out_prefix + '_strings.txt', ROOT)}")
    print("Sample UTF-16LE strings (first 35):")
    for vma, s in utf16_strs[:35]:
        print(f"  {vma:#010x}: {s}")


def main():
    analyze_app(
        os.path.join(ROOT, "apps", "6r45_1", "6r45_1.app"),
        os.path.join(ROOT, "analysis", "6r45_1_imports.tsv"),
        os.path.join(ROOT, "analysis", "6r45_1"),
    )
    analyze_app(
        os.path.join(ROOT, "apps", "6r45", "6r45.app"),
        os.path.join(ROOT, "analysis", "6r45_imports.tsv"),
        os.path.join(ROOT, "analysis", "6r45"),
    )


if __name__ == "__main__":
    main()
