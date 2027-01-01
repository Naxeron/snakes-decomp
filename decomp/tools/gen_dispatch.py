#!/usr/bin/env python3
"""Generate standalone native C dispatcher (src/decomp/decomp_dispatch.c)
and Symbian IAT metadata table (src/runtime/iat_table.h) with zero
static-recompiled ARM shards."""
import os
import sys

DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(DECOMP_ROOT)
sys.path.insert(0, os.path.join(ROOT, "refs", "ngage-toolchain", "python"))
sys.path.insert(0, os.path.join(DECOMP_ROOT, "recomp"))

from ngage import e32image
import arm2c
from decomp_hooks import DECOMP_FUNCS


def main():
    app_path = os.path.join(ROOT, "apps", "6r45_1", "6r45_1.app")
    imports_tsv = os.path.join(ROOT, "analysis", "6r45_1_imports.tsv")
    buf = open(app_path, "rb").read()
    img = e32image.parse(buf)
    h = img["header"]
    code = img["code"]
    base = h["code_base"]
    text_size = h["text_size"]
    relocs = set(o for o, _ in img["code_relocs"])

    stub_to_idx, iat_meta = arm2c.load_stubs(imports_tsv, code, base, text_size)
    switch_tables, table_words, case_targets = arm2c.find_switch_tables(code, base, relocs)
    roots, _cfgs = arm2c.discover_functions(
        code, base, h, relocs, stub_to_idx, switch_tables, table_words, case_targets
    )

    missing = sorted(r for r in roots if r not in DECOMP_FUNCS)
    if missing:
        print(f"ERROR: {len(missing)} unhooked functions remain: {[hex(x) for x in missing[:10]]}")
        sys.exit(1)

    extra = sorted(a for a in DECOMP_FUNCS if a not in roots)
    all_decomp = sorted(set(roots) | set(DECOMP_FUNCS.keys()))

    # 1. Emit standalone decomp/src/decomp/decomp_dispatch.c
    out_disp = os.path.join(DECOMP_ROOT, "src", "decomp", "decomp_dispatch.c")
    lines = [
        "/* Standalone native C dispatcher for Snakes (6r45_1.app) — zero recompiled ARM shards. */\n",
        "#include \"decomp_hooks.h\"\n",
        "#include \"../runtime/mem.h\"\n",
        "#include \"../runtime/hle.h\"\n",
        "#include <stdio.h>\n",
        "#include <stdlib.h>\n\n",
        "void hle_thunk_dispatch(Cpu *cpu, uint32_t addr);\n\n",
        "void recomp_call(Cpu *cpu, uint32_t addr) {\n",
        "    cpu->calls++;\n",
        "    if (addr >= HLE_THUNK_BASE && addr < HLE_THUNK_END) {\n",
        "        hle_thunk_dispatch(cpu, addr);\n",
        "        return;\n",
        "    }\n",
        "    switch (addr) {\n",
    ]
    for va in all_decomp:
        fn = DECOMP_FUNCS[va]
        lines.append(f"        case 0x{va:08X}u: (void){fn}(cpu); return;\n")
    for svma, iat_idx in sorted(stub_to_idx.items()):
        lines.append(f"        case 0x{svma:08X}u: hle_dispatch(cpu, {iat_idx}); return;\n")
    lines.extend([
        "        default:\n",
        "            fprintf(stderr, \"[DECOMP FATAL] unknown call target 0x%08X (lr=0x%08X r0=0x%08X)\\n\",\n",
        "                    addr, cpu->r[14], cpu->r[0]);\n",
        "            abort();\n",
        "    }\n",
        "}\n",
    ])
    with open(out_disp, "w", encoding="utf-8") as f:
        f.writelines(lines)

    # 2. Emit decomp/src/runtime/iat_table.h
    out_iat = os.path.join(DECOMP_ROOT, "src", "runtime", "iat_table.h")
    iat_lines = [
        "#ifndef SNAKES_IAT_TABLE_H\n",
        "#define SNAKES_IAT_TABLE_H\n\n",
        f"#define IAT_COUNT {len(iat_meta)}\n\n",
        "typedef struct IatEntry { const char *dll; int ordinal; const char *name; } IatEntry;\n",
        "static const IatEntry g_iat_table[IAT_COUNT] = {\n",
    ]
    for idx, dll, ord_n, _m, dem in iat_meta:
        esc = dem.replace("\\", "\\\\").replace("\"", "\\\"")
        iat_lines.append(f'  {{ "{dll}", {ord_n}, "{esc}" }}, /* {idx} */\n')
    iat_lines.append("};\n\n#endif\n")
    with open(out_iat, "w", encoding="utf-8") as f:
        f.writelines(iat_lines)

    print(f"Generated {out_disp}: {len(roots)}/{len(roots)} (100.0%) decompiled functions "
          f"(+{len(extra)} extra entries) + {len(stub_to_idx)} Symbian HLE import stubs.")
    print(f"Generated {out_iat}: {len(iat_meta)} IAT entries.")


if __name__ == "__main__":
    main()
