#!/usr/bin/env python3
"""Map the full C++ class & translation-unit architecture of Snakes (6r45_1.app)."""
import json
import os
import re
import struct
import sys
from collections import Counter, defaultdict

DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(DECOMP_ROOT)
sys.path.insert(0, os.path.join(ROOT, "refs", "ngage-toolchain", "python"))
sys.path.insert(0, os.path.join(DECOMP_ROOT, "recomp"))

from ngage import e32image
import arm2c


def extract_strings(code, base):
    strs = {}
    for m in re.finditer(rb"(?:[ -~]\x00){4,}", code):
        vma = base + m.start()
        if vma >= 0x10095500:
            strs[vma] = ("u16", m.group().decode("utf-16le"))
    for m in re.finditer(rb"[ -~]{4,}", code):
        vma = base + m.start()
        if vma >= 0x10095500:
            s = m.group().decode("ascii")
            if any(c.isalpha() for c in s):
                strs[vma] = ("asc", s)
    return strs


def find_string_near(strs, addr):
    if addr in strs:
        return strs[addr][1]
    # Symbian TLitC16 starts with uint32 length followed immediately by UTF-16LE chars (+4)
    if (addr + 4) in strs:
        return strs[addr + 4][1]
    if (addr + 8) in strs:
        return strs[addr + 8][1]
    return None


def main():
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
    strs = extract_strings(code, base)

    # 1. Extract ALL vtables in 0x1009B000 .. base+code_size
    vtables = {}  # vtbl_vma -> list of (slot_idx, fn_vma, sym_or_none)
    # In EKA1 GCC 2.9x, vtables use 8-byte entries: (int16 delta, int16 pad, uint32 fn_ptr)
    # Wait: vtable pointer stored in object points to start of vtable (slot 0 = rtti/0 or slot 1 = first virtual)
    # Let's scan contiguous 8-byte runs where every +4 word is relocated into code!
    v_start = 0x1009B000 - base
    v_end = len(code)
    # First find all code-pointing relocs in vtable region
    vtbl_relocs = sorted(off for off in relocs if v_start <= off < v_end)
    visited = set()
    for off in vtbl_relocs:
        if off in visited:
            continue
        # Check if (off - 4) is 0x00000000 (standard GCC 2.9x 8-byte vtable slot header)
        run = []
        cur = off
        while cur in relocs and cur < v_end:
            val, = struct.unpack_from("<I", code, cur)
            if not (base <= val < arm2c.CODE_END_VMA):
                break
            run.append((cur, val))
            cur += 8
        if len(run) >= 2:
            for r_off, _ in run:
                visited.add(r_off)
            # Vtable base is typically 12 bytes before first fnptr (8-byte header slot 0 + 4-byte delta of slot 1)
            # Wait: let's also detect exact vtable base by checking literal pool references!
            vtbl_first_fn = base + run[0][0]
            entries = []
            for idx, (r_off, val) in enumerate(run):
                sym = None
                if val in stub_to_idx:
                    ii = stub_to_idx[val]
                    sym = f"{iat_meta[ii][1]}::{iat_meta[ii][4]}"
                entries.append((idx, val, sym))
            vtables[vtbl_first_fn] = entries

    # 2. Scan each function body for:
    #    - instruction count (approximate: until next func or STUB_START)
    #    - BL calls (internal + imports)
    #    - PC-relative LDR literal pool values (strings, vtables, float/const pointers)
    func_bounds = []
    for i, fvma in enumerate(funcs):
        if arm2c.STUB_START <= fvma < arm2c.STUB_END:
            continue
        nxt = funcs[i + 1] if i + 1 < len(funcs) else arm2c.CODE_END_VMA
        if fvma < arm2c.STUB_START and nxt > arm2c.STUB_START:
            nxt = arm2c.STUB_START
        func_bounds.append((fvma, nxt))

    vtbl_ref_by = defaultdict(list)  # vtbl_first_fn -> [func_vma]
    func_info = {}

    # Build quick lookup from exact address near vtbl_first_fn (offset -12, -8, -4, 0)
    vtbl_addr_map = {}
    for vf in vtables:
        for d in (-12, -8, -4, 0):
            vtbl_addr_map[vf + d] = vf

    for fvma, fend in func_bounds:
        calls_int = []
        calls_imp = []
        ref_strs = []
        ref_vtbls = []
        insn_list = cfgs.get(fvma, [])
        n_insns = len(insn_list)
        for vma in insn_list:
            off = vma - base
            w, = struct.unpack_from("<I", code, off)
            # BL
            if (w & 0x0F000000) == 0x0B000000 and (w >> 28) != 0xF:
                tgt = arm2c.branch_target(vma, w)
                if tgt in stub_to_idx:
                    ii = stub_to_idx[tgt]
                    calls_imp.append(f"{iat_meta[ii][1]}::{iat_meta[ii][4]}")
                elif base <= tgt < arm2c.CODE_END_VMA:
                    calls_int.append(tgt)
            # LDR Rd, [pc, #+/-imm12]
            elif (w & 0x0F7F0000) == 0x051F0000 and (w >> 28) != 0xF:
                u = (w >> 23) & 1
                imm12 = w & 0xFFF
                pool_vma = vma + 8 + (imm12 if u else -imm12)
                pool_off = pool_vma - base
                if 0 <= pool_off <= len(code) - 4:
                    val, = struct.unpack_from("<I", code, pool_off)
                    s = find_string_near(strs, val)
                    if s:
                        ref_strs.append(s)
                    if val in vtbl_addr_map:
                        vf = vtbl_addr_map[val]
                        ref_vtbls.append((val, vf))
                        vtbl_ref_by[vf].append((fvma, val))
        func_info[fvma] = {
            "start": fvma,
            "end": fend,
            "size": fend - fvma,
            "insns": n_insns,
            "calls_int": sorted(set(calls_int)),
            "calls_imp": sorted(set(calls_imp)),
            "strings": sorted(set(ref_strs)),
            "vtbls": sorted(set(vf for _, vf in ref_vtbls)),
        }

    # 3. Print all vtables with their Symbian bases & constructors!
    print(f"Total functions (excl stubs): {len(func_bounds)}, Total vtables: {len(vtables)}")
    print("\n================ ALL C++ VTABLES ================")
    for vf in sorted(vtables):
        ents = vtables[vf]
        bases = Counter()
        locals_list = []
        for idx, fn, sym in ents:
            if sym and "::" in sym:
                cls = sym.split("::")[1].split("(")[0] if sym.count("::") >= 2 else sym.split("::")[0]
                bases[cls] += 1
            elif sym is None:
                locals_list.append(fn)
        ctors = sorted(set(f for f, _ in vtbl_ref_by[vf]))
        exact_vmas = sorted(set(hex(v) for _, v in vtbl_ref_by[vf]))
        base_s = ", ".join(f"{k}({v})" for k, v in bases.most_common(3)) or "pure-game-class"
        fn_range = f"{min(locals_list):#010x}..{max(locals_list):#010x}" if locals_list else "-"
        print(f"  vtbl~{vf:#010x} (ptr={','.join(exact_vmas) or '?'}) slots={len(ents):2d} local={len(locals_list):2d} fns=[{fn_range}] ctors={[hex(c) for c in ctors[:4]]}  base=[{base_s}]")

    # 4. Bucket code into 0x4000-byte (16 KB) bands & show dominant strings + vtables + DLLs
    print("\n================ CODE ADDRESS MAP (16 KB BANDS) ================")
    bands = defaultdict(list)
    for fvma, info in sorted(func_info.items()):
        bands[fvma & ~0x3FFF].append(info)
    for b in sorted(bands):
        flist = bands[b]
        tot_insns = sum(x["insns"] for x in flist)
        all_s = []
        dlls = Counter()
        vts = set()
        for x in flist:
            all_s.extend(x["strings"])
            for imp in x["calls_imp"]:
                dlls[imp.split("::")[0]] += 1
            vts.update(x["vtbls"])
        # Filter out noisy generic markers
        clean_s = [s for s in dict.fromkeys(all_s) if "x:% 8.2f" not in s and "N-Gage SDK" not in s][:8]
        top_dll = ", ".join(f"{k}:{v}" for k, v in dlls.most_common(4))
        print(f"\n[{b:#010x}..{b+0x4000:#010x}] funcs={len(flist):3d} insns={tot_insns:5d} vtbls={len(vts):2d}  DLLs=[{top_dll}]")
        if clean_s:
            print(f"   strings: {clean_s}")

    # 5. Also identify every function referencing a string (translation unit anchor map!)
    print("\n================ TRANSLATION UNIT ANCHOR MAP (Functions with Strings) ================")
    for fvma, info in sorted(func_info.items()):
        clean_s = [s for s in info["strings"] if "x:% 8.2f" not in s and "N-Gage SDK" not in s]
        if clean_s:
            print(f"  {fvma:#010x} ({info['size']:4d}B): {clean_s[:5]}")

    # Save machine-readable JSON for decompilation tracking
    out_json = os.path.join(ROOT, "analysis", "arch_map.json")
    with open(out_json, "w") as f:
        json.dump({
            "func_count": len(func_bounds),
            "vtable_count": len(vtables),
            "vtables": {hex(k): [(i, hex(fn), sym) for i, fn, sym in v] for k, v in sorted(vtables.items())},
            "funcs": {hex(k): {
                "start": hex(v["start"]), "end": hex(v["end"]), "size": v["size"],
                "insns": v["insns"], "strings": v["strings"],
                "vtbls": [hex(x) for x in v["vtbls"]],
                "calls_int": [hex(x) for x in v["calls_int"]],
                "calls_imp": v["calls_imp"],
            } for k, v in sorted(func_info.items())},
        }, f, indent=1)
    print(f"\nSaved full map to {os.path.relpath(out_json, ROOT)}")


if __name__ == "__main__":
    main()
