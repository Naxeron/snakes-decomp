#!/usr/bin/env python3
"""Resolve all EKA1 E32Image imports against the N-Gage / S60 1st Ed SDK and PhantomLink DEF files."""
import glob
import os
import re
import struct
import sys

DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(DECOMP_ROOT)
sys.path.insert(0, os.path.join(ROOT, "refs", "ngage-toolchain", "python"))

from ngage import coff, e32image, gcc2mangle

SDK_LIBS = os.path.join(ROOT, "refs", "ngage-sdk", "6.1", "Series60", "Epoc32", "Release", "armi", "urel")
PHANTOM_DEFS = {
    "GAMECOMMS": os.path.join(ROOT, "refs", "PhantomLink", "dll", "variants", "def", "gamecomms_v7.def"),
    "SC_LIB": os.path.join(ROOT, "refs", "PhantomLink", "dll", "arena", "def", "sc_lib.def"),
    "SNAPCOMM": os.path.join(ROOT, "refs", "PhantomLink", "dll", "arena", "def", "snapcomm.def"),
}


def demangle_pretty(sym):
    try:
        d = gcc2mangle.demangle(sym)
    except Exception:
        return sym
    if d is None:
        return sym
    kind = d["kind"]
    scope = gcc2mangle.qual_name(d["scope"]) + "::" if d.get("scope") else ""
    if kind == "vtable":
        return f"vtable({gcc2mangle.qual_name(d['scope'])})"
    if kind == "tinfo_node":
        return f"typeinfo({gcc2mangle.qual_name(d['scope'])})"
    if kind == "tinfo_fn":
        return f"typeinfo_fn({gcc2mangle.qual_name(d['scope'])})"
    if kind == "static":
        return f"{scope}{d['name']}"
    if kind == "ctor":
        cls_leaf = d["scope"][1][-1][0]
        name = f"{scope}{cls_leaf}"
    elif kind == "dtor":
        cls_leaf = d["scope"][1][-1][0]
        name = f"{scope}~{cls_leaf}"
    elif kind == "op":
        name = f"{scope}operator{d['name']}"
    elif kind == "conv":
        name = f"{scope}operator {gcc2mangle.render_type(d['type'])}"
    else:
        name = f"{scope}{d['name']}"
    params = ", ".join(gcc2mangle.render_type(p) for p in d.get("params", []))
    if d.get("variadic"):
        params = params + (", ..." if params else "...")
    const = " const" if d.get("const") else ""
    return f"{name}({params}){const}"


def build_ordinal_db():
    """Map uppercase DLL base name (and full NAME[uid].DLL) -> {ordinal: (mangled, demangled, is_code)}."""
    db = {}
    for lib_path in sorted(glob.glob(os.path.join(SDK_LIBS, "*.lib"))):
        data = open(lib_path, "rb").read()
        try:
            dll_name, imports = coff.read_import_library(data)
        except Exception:
            continue
        if not dll_name or not imports:
            continue
        stem = os.path.splitext(os.path.basename(lib_path))[0].upper()
        base = dll_name.split("[")[0].split(".")[0].upper()
        table = {}
        for sym, ord_num, is_code in imports:
            table[ord_num] = (sym, demangle_pretty(sym), is_code)
        db[base] = table
        db[stem] = table
        db[dll_name.upper()] = table

    # Load PhantomLink .def files
    def_re = re.compile(r"^\s*(\S+)\s+@\s*(\d+)")
    for dll_base, def_path in PHANTOM_DEFS.items():
        if not os.path.exists(def_path):
            continue
        table = db.setdefault(dll_base, {})
        with open(def_path, encoding="latin-1") as f:
            for line in f:
                m = def_re.match(line)
                if m:
                    sym, ord_num = m.group(1), int(m.group(2))
                    table[ord_num] = (sym, demangle_pretty(sym), True)
    return db


def analyze_e32(path, db, out_tsv):
    buf = open(path, "rb").read()
    img = e32image.parse(buf)
    h = img["header"]
    probs = e32image.verify(buf)
    print(f"\n================ {os.path.relpath(path, ROOT)} ================")
    print(f"UIDs: {h['uid1']:#010x} {h['uid2']:#010x} {h['uid3']:#010x}  flags={h['flags']:#x}")
    print(f"code_base={h['code_base']:#010x} code_size={h['code_size']:#x} text_size={h['text_size']:#x} entry={h['entry']:#x}")
    print(f"data_size={h['data_size']:#x} bss_size={h['bss_size']:#x} exports={h['export_count']} relocs={len(img['code_relocs'])} verify={'OK' if not probs else probs}")

    # In EKA1 E32Image, IAT sits right at offset text_size in code section, holding flat list of imported ordinals
    iat_base_off = h["text_size"]
    iat_idx = 0
    rows = []
    resolved = 0
    unresolved_by_dll = {}
    for dll_full, ords in img["imports"]:
        dll_base = dll_full.split("[")[0].split(".")[0].upper()
        table = db.get(dll_full.upper()) or db.get(dll_base) or {}
        miss = []
        for ord_num in ords:
            iat_off = iat_base_off + iat_idx * 4
            iat_vma = h["code_base"] + iat_off
            iat_idx += 1
            entry = table.get(ord_num)
            if entry:
                mangled, pretty, is_code = entry
                resolved += 1
            else:
                mangled, pretty, is_code = f"{dll_base}@{ord_num}", f"UNKNOWN::{dll_base}@{ord_num}", True
                miss.append(ord_num)
            rows.append((iat_vma, iat_off, dll_base, dll_full, ord_num, mangled, pretty))
        if miss:
            unresolved_by_dll[dll_full] = miss

    total = len(rows)
    print(f"Imports: {resolved}/{total} resolved ({resolved/total*100:.1f}%) across {len(img['imports'])} DLLs")
    if unresolved_by_dll:
        print("Unresolved DLLs / ordinals:")
        for d, ords in unresolved_by_dll.items():
            print(f"  {d}: {len(ords)} unresolved -> {ords}")

    os.makedirs(os.path.dirname(out_tsv), exist_ok=True)
    with open(out_tsv, "w", encoding="utf-8") as f:
        f.write("iat_vma\tiat_off\tdll\tordinal\tmangled\tdemangled\n")
        for iat_vma, iat_off, dll_base, _full, ord_num, mangled, pretty in rows:
            f.write(f"{iat_vma:#010x}\t{iat_off:#08x}\t{dll_base}\t{ord_num}\t{mangled}\t{pretty}\n")
    return rows


def main():
    db = build_ordinal_db()
    print(f"Loaded ordinal tables for {len(db)} DLL keys from SDK + PhantomLink")
    analyze_e32(os.path.join(ROOT, "apps", "6r45_1", "6r45_1.app"), db, os.path.join(ROOT, "analysis", "6r45_1_imports.tsv"))
    analyze_e32(os.path.join(ROOT, "apps", "6r45", "6r45.app"), db, os.path.join(ROOT, "analysis", "6r45_imports.tsv"))


if __name__ == "__main__":
    main()
