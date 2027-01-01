#!/usr/bin/env python3
"""ARMv4T EKA1 E32Image -> C static recompiler for Snakes (6r45_1.app)."""
import os
import struct
import sys
from collections import deque

DECOMP_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(DECOMP_ROOT)
sys.path.insert(0, os.path.join(ROOT, "refs", "ngage-toolchain", "python"))

from ngage import e32image

CODE_END_VMA = 0x10095514  # end of .gnu.linkonce.t code before .rodata strings
STUB_START   = 0x1009237C
STUB_END     = 0x100948D8
TRAP_STUB    = 0x10092EAC  # EUSER::TTrap::Trap(int &)

# Native C/C++ hook overrides (now handled directly inside decompiled rasterizer_sw.c)
HOOKED_FUNCS = {
}

from decomp_hooks import DECOMP_FUNCS


def ror32(v, n):
    n &= 31
    return ((v >> n) | (v << (32 - n))) & 0xFFFFFFFF if n else v


def load_stubs(imports_tsv, code, base, text_size):
    iat_to_idx = {}
    iat_meta = []
    with open(imports_tsv, encoding="utf-8") as f:
        next(f)
        for idx, line in enumerate(f):
            iat_vma, _off, dll, ord_s, mangled, demangled = line.rstrip("\n").split("\t")
            v = int(iat_vma, 16)
            iat_to_idx[v] = idx
            iat_meta.append((idx, dll, int(ord_s), mangled, demangled))
    stub_to_idx = {}
    for off in range(0, text_size - 12, 4):
        w0, w1, w2, w3 = struct.unpack_from("<4I", code, off)
        if w0 == 0xE59FC004 and w1 == 0xE59CC000 and w2 == 0xE12FFF1C and w3 in iat_to_idx:
            stub_to_idx[base + off] = iat_to_idx[w3]
    return stub_to_idx, iat_meta


def find_switch_tables(code, base, relocs):
    """Find all `ldrls pc, [pc, rX, lsl #2]` switch tables."""
    tables = {}      # ldrls_vma -> (rm, default_vma, [case_vmas])
    table_words = set()
    case_targets = set()
    for off in range(4, CODE_END_VMA - base, 4):
        w, = struct.unpack_from("<I", code, off)
        if (w & 0xFFFFFFF0) == 0x979FF100:
            rm = w & 0xF
            prev, = struct.unpack_from("<I", code, off - 4)
            rot = ((prev >> 8) & 0xF) * 2
            imm8 = prev & 0xFF
            max_case = ror32(imm8, rot)
            # Next word (off + 4) is `b default`
            b_def, = struct.unpack_from("<I", code, off + 4)
            imm24 = b_def & 0x00FFFFFF
            if imm24 & 0x00800000:
                imm24 |= ~0x00FFFFFF
            def_vma = (base + off + 4 + 8 + (imm24 << 2)) & 0xFFFFFFFF
            cases = []
            for i in range(max_case + 1):
                tw_off = off + 8 + i * 4
                assert tw_off in relocs, f"missing reloc in switch table at {base+off:#x}"
                tgt, = struct.unpack_from("<I", code, tw_off)
                cases.append(tgt)
                table_words.add(base + tw_off)
                case_targets.add(tgt)
            tables[base + off] = (rm, def_vma, cases)
    return tables, table_words, case_targets


def is_branch(w):
    return (w & 0x0E000000) == 0x0A000000 and (w >> 28) != 0xF


def branch_target(vma, w):
    imm24 = w & 0x00FFFFFF
    if imm24 & 0x00800000:
        imm24 |= ~0x00FFFFFF
    return (vma + 8 + (imm24 << 2)) & 0xFFFFFFFF


def is_bx(w):
    return (w & 0x0FFFFFF0) == 0x012FFF10 and (w >> 28) != 0xF


def is_mov_lr_pc(w):
    # mov[cond] lr, pc  ->  cond 0001 1010 0000 1110 0000 0000 1111 = x1a0e00f
    return (w & 0x0FFFFFFF) == 0x01A0E00F and (w >> 28) != 0xF


def discover_functions(code, base, h, relocs, stub_to_idx, switch_tables, table_words, case_targets):
    """Discover all callable function entry points."""
    roots = set()
    # Entry + exports
    roots.add(base + h["entry"])
    exp_off = h["export_dir_offset"] - h["code_offset"]
    for e in struct.unpack_from(f"<{h['export_count']}I", code, exp_off):
        roots.add(base + e)

    # All BL targets across code region (excluding import stubs)
    for off in range(0, CODE_END_VMA - base, 4):
        vma = base + off
        if STUB_START <= vma < STUB_END or vma in table_words or off in relocs:
            continue
        w, = struct.unpack_from("<I", code, off)
        if (w & 0x0F000000) == 0x0B000000 and (w >> 28) != 0xF:
            tgt = branch_target(vma, w)
            if base <= tgt < CODE_END_VMA and tgt not in stub_to_idx:
                roots.add(tgt)

    # All relocated pointers from vtables (0x1009b000..0x1009c708) and code pointers in relocs
    # pointing into [base, CODE_END_VMA) that are NOT inside switch tables and NOT in stub range
    for off in sorted(relocs):
        src_vma = base + off
        if src_vma in table_words:
            continue
        tgt, = struct.unpack_from("<I", code, off)
        if base <= tgt < CODE_END_VMA and (tgt & 3) == 0:
            if STUB_START <= tgt < STUB_END:
                continue
            if tgt in case_targets:
                continue
            # Check that target is a plausible ARM instruction (not a string/data table in .text)
            # In vtables (>= 0x1009b000) every code pointer is definitely a function!
            tw, = struct.unpack_from("<I", code, tgt - base)
            cond = tw >> 28
            if src_vma >= 0x1009B000:
                roots.add(tgt)
            elif cond == 0xE:
                # Could be a TCallBack / comparator / cleanup function pointer!
                # Exclude literal pools / data tables: check if it looks like push/mov/ldr/sub/add/b/bx/cmp/tst
                op = (tw >> 24) & 0xF
                if op in (0x0, 0x1, 0x2, 0x3, 0x4, 0x5, 0x8, 0x9, 0xA, 0xB):
                    # Verify it isn't actually a literal-pool reloc itself
                    if (tgt - base) not in relocs:
                        roots.add(tgt)

    # Also add PUSH {..., lr} prologues that might only be reached indirectly
    for off in range(0, CODE_END_VMA - base, 4):
        vma = base + off
        if STUB_START <= vma < STUB_END or vma in table_words or off in relocs:
            continue
        w, = struct.unpack_from("<I", code, off)
        if (w & 0xFFFFC000) == 0xE92D4000 or w == 0xE52DE004:
            if vma not in case_targets:
                roots.add(vma)

    # Iteratively trace each function's CFG; detect external tail calls (unconditional/conditional B to another root)
    sorted_roots = sorted(roots)
    root_set = set(sorted_roots)

    def trace_cfg(start_vma):
        visited = set()
        q = deque([start_vma])
        while q:
            pc = q.popleft()
            if pc in visited:
                continue
            if not (base <= pc < CODE_END_VMA) or (STUB_START <= pc < STUB_END):
                continue
            # Do not fall into another root (except start_vma itself)
            if pc != start_vma and pc in root_set:
                continue
            visited.add(pc)
            off = pc - base
            w, = struct.unpack_from("<I", code, off)
            cond = w >> 28

            # Switch table ldrls pc, [pc, rX, lsl #2]
            if pc in switch_tables:
                _rm, def_vma, cases = switch_tables[pc]
                q.append(def_vma)
                for c in cases:
                    q.append(c)
                continue

            # Paired mov[cond] lr, pc; bx[cond] rX
            if is_mov_lr_pc(w) and (off + 4) < (CODE_END_VMA - base):
                w2, = struct.unpack_from("<I", code, off + 4)
                if is_bx(w2) and (w2 >> 28) == cond:
                    # Pair consumes pc and pc+4, continues at pc+8
                    q.append(pc + 8)
                    continue

            # Branch B / BL
            if is_branch(w):
                is_link = (w >> 24) & 1
                tgt = branch_target(pc, w)
                if is_link:
                    q.append(pc + 4)
                else:
                    if tgt not in stub_to_idx and tgt not in root_set:
                        q.append(tgt)
                    if cond != 0xE:
                        q.append(pc + 4)
                continue

            # Standalone BX
            if is_bx(w):
                if cond != 0xE:
                    q.append(pc + 4)
                continue

            # LDM with PC
            if (w & 0x0E108000) == 0x08108000 and cond != 0xF:
                if cond != 0xE:
                    q.append(pc + 4)
                continue

            # Normal instruction -> fallthrough
            q.append(pc + 4)
        return sorted(visited)

    # First pass: trace all roots; if a `B` jumps to a non-root that is BEFORE start_vma or far away,
    # it might be a shared tail block — wait: our trace_cfg already includes internal blocks cleanly!
    # Check if any `B` targets a stub or another root -> handled cleanly as tail calls!
    cfgs = {}
    for r in sorted_roots:
        cfgs[r] = trace_cfg(r)

    return sorted_roots, cfgs


def reg_expr(r, pc_val):
    return f"0x{pc_val:08X}u" if r == 15 else f"r[{r}]"


def emit_operand2(w, pc_val, want_carry):
    """Return (expr_str, carry_expr_str_or_None) for Data Processing Operand2."""
    is_imm = (w >> 25) & 1
    if is_imm:
        rot = ((w >> 8) & 0xF) * 2
        imm8 = w & 0xFF
        val = ror32(imm8, rot)
        if not want_carry:
            return f"0x{val:08X}u", None
        if rot == 0:
            return f"0x{val:08X}u", "cpu->C"
        return f"0x{val:08X}u", f"{(val >> 31) & 1}u"
    rm = w & 0xF
    rm_s = reg_expr(rm, pc_val)
    stype = (w >> 5) & 3
    if (w >> 4) & 1:
        # Register shift
        rs = (w >> 8) & 0xF
        rs_s = reg_expr(rs, pc_val)
        return f"arm_shift_reg({rm_s}, {stype}u, {rs_s}, cpu->C, &sh_c)", "sh_c"
    else:
        amt = (w >> 7) & 0x1F
        if stype == 0 and amt == 0:
            return rm_s, ("cpu->C" if want_carry else None)
        if not want_carry:
            if stype == 0:
                return f"({rm_s} << {amt}u)", None
            if stype == 1:
                return ("0u" if amt == 0 else f"({rm_s} >> {amt}u)"), None
            if stype == 2:
                return (f"((uint32_t)((int32_t){rm_s} >> 31))" if amt == 0 else f"((uint32_t)((int32_t){rm_s} >> {amt}u))"), None
            if stype == 3:
                if amt == 0:
                    return f"(((uint32_t)cpu->C << 31) | ({rm_s} >> 1))", None
                return f"arm_ror32({rm_s}, {amt}u)", None
        return f"arm_shift_imm({rm_s}, {stype}u, {amt}u, cpu->C, &sh_c)", "sh_c"


def lift_instruction(pc, w, next_w, func_addrs_set, root_set, stub_to_idx, switch_tables, unknown_list):
    """Lift a single ARMv4 instruction at `pc`. Returns (lines, consumed_extra_word)."""
    cond = w >> 28
    pc8 = (pc + 8) & 0xFFFFFFFF
    lines = []

    def wrap_cond(body_lines):
        if cond == 0xE:
            return body_lines
        out = [f"if (arm_cond(cpu, {cond}u)) {{"]
        for bl in body_lines:
            out.append("  " + bl)
        out.append("}")
        return out

    # 0. Switch table `ldrls pc, [pc, rX, lsl #2]`
    if pc in switch_tables:
        rm, def_vma, cases = switch_tables[pc]
        lines.append(f"if (arm_cond(cpu, 9u)) {{")
        lines.append(f"  switch (r[{rm}]) {{")
        for idx, tgt in enumerate(cases):
            if tgt in func_addrs_set:
                lines.append(f"    case {idx}u: goto L_{tgt:08X};")
            else:
                lines.append(f"    case {idx}u: recomp_call(cpu, 0x{tgt:08X}u); return;")
        lines.append(f"    default: break;")
        lines.append(f"  }}")
        lines.append(f"}}")
        if def_vma in func_addrs_set:
            lines.append(f"goto L_{def_vma:08X};")
        else:
            lines.append(f"recomp_call(cpu, 0x{def_vma:08X}u); return;")
        return lines, False

    # 1. Paired `mov[cond] lr, pc; bx[cond] rX` (indirect call)
    if is_mov_lr_pc(w) and next_w is not None and is_bx(next_w) and (next_w >> 28) == cond:
        rm = next_w & 0xF
        body = [
            f"r[14] = 0x{(pc + 8):08X}u;",
            f"recomp_call(cpu, r[{rm}]);",
        ]
        return wrap_cond(body), True

    # 2. Branch / Branch-with-Link
    if is_branch(w):
        is_link = (w >> 24) & 1
        tgt = branch_target(pc, w)
        if is_link:
            if tgt == TRAP_STUB:
                # Inline setjmp for Symbian TTrap::Trap(TInt& aResult)
                body = [
                    "{",
                    "  TrapFrame *_tf = hle_trap_push(cpu, r[0], r[1]);",
                    "  if (setjmp(_tf->env) == 0) { r[0] = 0; }",
                    "  else { hle_trap_caught(cpu, _tf); }",
                    "}",
                ]
            elif tgt in stub_to_idx:
                body = [f"r[14] = 0x{(pc + 4):08X}u; hle_dispatch(cpu, {stub_to_idx[tgt]});"]
            elif tgt in root_set:
                body = [f"r[14] = 0x{(pc + 4):08X}u; sub_{tgt:08X}(cpu);"]
            else:
                body = [f"r[14] = 0x{(pc + 4):08X}u; recomp_call(cpu, 0x{tgt:08X}u);"]
        else:
            if tgt in stub_to_idx:
                body = [f"hle_dispatch(cpu, {stub_to_idx[tgt]}); return;"]
            elif tgt in func_addrs_set:
                body = [f"goto L_{tgt:08X};"]
            elif tgt in root_set:
                body = [f"sub_{tgt:08X}(cpu); return;"]
            else:
                body = [f"recomp_call(cpu, 0x{tgt:08X}u); return;"]
        return wrap_cond(body), False

    # 3. Standalone BX rX
    if is_bx(w):
        rm = w & 0xF
        if rm == 14:
            body = ["return;"]
        else:
            body = [
                f"{{ uint32_t _t = r[{rm}]; if (_t == _entry_lr) return; r[14] = _entry_lr; recomp_call(cpu, _t); return; }}"
            ]
        return wrap_cond(body), False

    # 4. Multiply / Multiply Long (bits 27:24 == 0000 and 7:4 == 1001)
    if (w & 0x0F0000F0) == 0x00000090:
        op23_21 = (w >> 21) & 7
        s_bit = (w >> 20) & 1
        rd_hi = (w >> 16) & 0xF
        rd_lo = (w >> 12) & 0xF
        rs = (w >> 8) & 0xF
        rm = w & 0xF
        if op23_21 == 0:  # MUL
            body = [f"r[{rd_hi}] = r[{rm}] * r[{rs}];"]
            if s_bit:
                body.append(f"arm_set_nz(cpu, r[{rd_hi}]);")
            return wrap_cond(body), False
        elif op23_21 == 1:  # MLA
            body = [f"r[{rd_hi}] = r[{rm}] * r[{rs}] + r[{rd_lo}];"]
            if s_bit:
                body.append(f"arm_set_nz(cpu, r[{rd_hi}]);")
            return wrap_cond(body), False
        elif op23_21 in (4, 5, 6, 7):  # UMULL, UMLAL, SMULL, SMLAL
            signed = op23_21 >= 6
            accum = (op23_21 & 1) != 0
            cast = "(int64_t)(int32_t)" if signed else "(uint64_t)"
            body = [f"{{ uint64_t _p = (uint64_t)({cast}r[{rm}] * {cast}r[{rs}]);"]
            if accum:
                body.append(f"  _p += ((uint64_t)r[{rd_hi}] << 32) | (uint64_t)r[{rd_lo}];")
            body.append(f"  r[{rd_lo}] = (uint32_t)_p; r[{rd_hi}] = (uint32_t)(_p >> 32);")
            if s_bit:
                body.append(f"  cpu->N = (uint8_t)(_p >> 63); cpu->Z = (uint8_t)(_p == 0);")
            body.append("}")
            return wrap_cond(body), False

    # 5. Halfword / Signed Byte Data Transfer (bits 27:25 == 000, bit7==1, bit4==1, bits6:5 != 00)
    if (w & 0x0E000090) == 0x00000090 and ((w >> 5) & 3) != 0:
        P = (w >> 24) & 1
        U = (w >> 23) & 1
        I = (w >> 22) & 1
        W = (w >> 21) & 1
        L = (w >> 20) & 1
        rn = (w >> 16) & 0xF
        rd = (w >> 12) & 0xF
        sh = (w >> 5) & 3
        if I:
            imm = (((w >> 8) & 0xF) << 4) | (w & 0xF)
            off_s = f"0x{imm:X}u"
        else:
            rm = w & 0xF
            off_s = reg_expr(rm, pc8)
        base_s = reg_expr(rn, pc8)
        sign = "+" if U else "-"
        body = ["{"]
        if P:
            body.append(f"  uint32_t _a = {base_s} {sign} {off_s};")
            if W and rn != 15:
                body.append(f"  r[{rn}] = _a;")
        else:
            body.append(f"  uint32_t _a = {base_s};")
            if rn != 15:
                body.append(f"  r[{rn}] = _a {sign} {off_s};")
        if L:
            if sh == 1:    # LDRH
                body.append(f"  r[{rd}] = (uint32_t)mem_r16(_a);")
            elif sh == 2:  # LDRSB
                body.append(f"  r[{rd}] = (uint32_t)(int32_t)(int8_t)mem_r8(_a);")
            elif sh == 3:  # LDRSH
                body.append(f"  r[{rd}] = (uint32_t)(int32_t)(int16_t)mem_r16(_a);")
        else:
            if sh == 1:    # STRH
                body.append(f"  mem_w16(_a, (uint16_t)r[{rd}]);")
            else:
                unknown_list.append((pc, w, "halfword_store_sh"))
        body.append("}")
        return wrap_cond(body), False

    # 6. Single Data Transfer: LDR/STR/LDRB/STRB (bits 27:26 == 01)
    if (w & 0x0C000000) == 0x04000000:
        I = (w >> 25) & 1
        P = (w >> 24) & 1
        U = (w >> 23) & 1
        B = (w >> 22) & 1
        W = (w >> 21) & 1
        L = (w >> 20) & 1
        rn = (w >> 16) & 0xF
        rd = (w >> 12) & 0xF
        if not I:
            imm12 = w & 0xFFF
            off_s = f"0x{imm12:X}u"
        else:
            rm = w & 0xF
            stype = (w >> 5) & 3
            amt = (w >> 7) & 0x1F
            rm_s = reg_expr(rm, pc8)
            if stype == 0 and amt == 0:
                off_s = rm_s
            elif stype == 0:
                off_s = f"({rm_s} << {amt}u)"
            elif stype == 1:
                off_s = "0u" if amt == 0 else f"({rm_s} >> {amt}u)"
            elif stype == 2:
                off_s = f"((uint32_t)((int32_t){rm_s} >> 31))" if amt == 0 else f"((uint32_t)((int32_t){rm_s} >> {amt}u))"
            else:
                off_s = f"(((uint32_t)cpu->C << 31) | ({rm_s} >> 1))" if amt == 0 else f"arm_ror32({rm_s}, {amt}u)"
        base_s = reg_expr(rn, pc8)
        sign = "+" if U else "-"
        body = ["{"]
        if P:
            body.append(f"  uint32_t _a = {base_s} {sign} {off_s};")
            if W and rn != 15:
                body.append(f"  r[{rn}] = _a;")
        else:
            body.append(f"  uint32_t _a = {base_s};")
            if rn != 15:
                body.append(f"  r[{rn}] = _a {sign} {off_s};")
        if L:
            if B:
                body.append(f"  r[{rd}] = (uint32_t)mem_r8(_a);")
            else:
                if rd == 15:
                    body.append(f"  uint32_t _t = mem_r32_arm(_a); if (_t == _entry_lr) return; r[14] = _entry_lr; recomp_call(cpu, _t); return;")
                else:
                    body.append(f"  r[{rd}] = mem_r32_arm(_a);")
        else:
            val_s = f"0x{(pc + 12):08X}u" if rd == 15 else f"r[{rd}]"
            if B:
                body.append(f"  mem_w8(_a, (uint8_t){val_s});")
            else:
                body.append(f"  mem_w32(_a, {val_s});")
        body.append("}")
        return wrap_cond(body), False

    # 7. Block Data Transfer: LDM/STM (bits 27:25 == 100)
    if (w & 0x0E000000) == 0x08000000:
        P = (w >> 24) & 1
        U = (w >> 23) & 1
        W = (w >> 21) & 1
        L = (w >> 20) & 1
        rn = (w >> 16) & 0xF
        reglist = w & 0xFFFF
        regs = [i for i in range(16) if (reglist >> i) & 1]
        nregs = len(regs)
        body = ["{"]
        body.append(f"  uint32_t _base = r[{rn}];")
        if U:
            start_expr = "_base + 4u" if P else "_base"
            new_base = f"_base + {nregs * 4}u"
        else:
            start_expr = f"_base - {nregs * 4}u" if P else f"_base - {nregs * 4 - 4}u"
            new_base = f"_base - {nregs * 4}u"
        body.append(f"  uint32_t _a = {start_expr};")
        if L:
            has_pc = 15 in regs
            if W and (rn not in regs):
                body.append(f"  r[{rn}] = {new_base};")
            for idx, rnum in enumerate(regs):
                if rnum == 15:
                    body.append(f"  uint32_t _pc_tgt = mem_r32(_a + {idx * 4}u);")
                else:
                    body.append(f"  r[{rnum}] = mem_r32(_a + {idx * 4}u);")
            if has_pc:
                body.append("  if (_pc_tgt == _entry_lr) return; r[14] = _entry_lr; recomp_call(cpu, _pc_tgt); return;")
        else:
            for idx, rnum in enumerate(regs):
                val_s = f"0x{(pc + 12):08X}u" if rnum == 15 else f"r[{rnum}]"
                body.append(f"  mem_w32(_a + {idx * 4}u, {val_s});")
            if W:
                body.append(f"  r[{rn}] = {new_base};")
        body.append("}")
        return wrap_cond(body), False

    # 8. Data Processing (bits 27:26 == 00)
    if (w & 0x0C000000) == 0x00000000:
        opcode = (w >> 21) & 0xF
        s_bit = (w >> 20) & 1
        rn = (w >> 16) & 0xF
        rd = (w >> 12) & 0xF
        # Check for MRS/MSR (bits 24:23 == 10 and S == 0)
        if not s_bit and opcode in (8, 9, 10, 11):
            unknown_list.append((pc, w, "mrs_msr"))
            return [f"/* UNHANDLED MRS/MSR @ 0x{pc:08X} */"], False

        is_logic = opcode in (0, 1, 8, 9, 12, 13, 14, 15)
        want_c = bool(s_bit and is_logic)
        # Note: if register-specified shift and rn==15, pc is pc+12, otherwise pc+8
        reg_shift = ((w >> 25) & 1) == 0 and ((w >> 4) & 1) == 1
        pc_eff = (pc + 12) & 0xFFFFFFFF if reg_shift else pc8
        op2_s, c_s = emit_operand2(w, pc_eff, want_c)
        rn_s = reg_expr(rn, pc_eff)

        body = []
        need_block = (c_s == "sh_c") or (rd == 15)
        if need_block:
            body.append("{")
        if c_s == "sh_c":
            body.append("  uint8_t sh_c = cpu->C;")

        dst = "_pc_res" if rd == 15 else f"r[{rd}]"
        if rd == 15 and opcode not in (8, 9, 10, 11):
            body.append("  uint32_t _pc_res;")

        if opcode == 0:    # AND
            body.append(f"  {dst} = {rn_s} & ({op2_s});")
        elif opcode == 1:  # EOR
            body.append(f"  {dst} = {rn_s} ^ ({op2_s});")
        elif opcode == 2:  # SUB
            if s_bit: body.append(f"  {dst} = arm_sub_s(cpu, {rn_s}, {op2_s}, 1u);")
            else:     body.append(f"  {dst} = {rn_s} - ({op2_s});")
        elif opcode == 3:  # RSB
            if s_bit: body.append(f"  {dst} = arm_sub_s(cpu, {op2_s}, {rn_s}, 1u);")
            else:     body.append(f"  {dst} = ({op2_s}) - {rn_s};")
        elif opcode == 4:  # ADD
            if s_bit: body.append(f"  {dst} = arm_add_s(cpu, {rn_s}, {op2_s}, 0u);")
            else:     body.append(f"  {dst} = {rn_s} + ({op2_s});")
        elif opcode == 5:  # ADC
            if s_bit: body.append(f"  {dst} = arm_add_s(cpu, {rn_s}, {op2_s}, cpu->C);")
            else:     body.append(f"  {dst} = {rn_s} + ({op2_s}) + cpu->C;")
        elif opcode == 6:  # SBC
            if s_bit: body.append(f"  {dst} = arm_sub_s(cpu, {rn_s}, {op2_s}, cpu->C);")
            else:     body.append(f"  {dst} = {rn_s} - ({op2_s}) - (1u - cpu->C);")
        elif opcode == 7:  # RSC
            if s_bit: body.append(f"  {dst} = arm_sub_s(cpu, {op2_s}, {rn_s}, cpu->C);")
            else:     body.append(f"  {dst} = ({op2_s}) - {rn_s} - (1u - cpu->C);")
        elif opcode == 8:  # TST
            body.append(f"  arm_set_nzc(cpu, {rn_s} & ({op2_s}), {c_s});")
        elif opcode == 9:  # TEQ
            body.append(f"  arm_set_nzc(cpu, {rn_s} ^ ({op2_s}), {c_s});")
        elif opcode == 10: # CMP
            body.append(f"  (void)arm_sub_s(cpu, {rn_s}, {op2_s}, 1u);")
        elif opcode == 11: # CMN
            body.append(f"  (void)arm_add_s(cpu, {rn_s}, {op2_s}, 0u);")
        elif opcode == 12: # ORR
            body.append(f"  {dst} = {rn_s} | ({op2_s});")
        elif opcode == 13: # MOV
            body.append(f"  {dst} = {op2_s};")
        elif opcode == 14: # BIC
            body.append(f"  {dst} = {rn_s} & ~({op2_s});")
        elif opcode == 15: # MVN
            body.append(f"  {dst} = ~({op2_s});")

        if s_bit and is_logic and opcode not in (8, 9):
            body.append(f"  arm_set_nzc(cpu, {dst}, {c_s});")

        if rd == 15 and opcode not in (8, 9, 10, 11):
            body.append("  if (_pc_res == _entry_lr) return; r[14] = _entry_lr; recomp_call(cpu, _pc_res); return;")
        if need_block:
            body.append("}")
        return wrap_cond(body), False

    unknown_list.append((pc, w, "unknown"))
    return [f"/* UNKNOWN ARM 0x{w:08X} @ 0x{pc:08X} */"], False


def main():
    app_path = os.path.join(ROOT, "apps", "6r45_1", "6r45_1.app")
    imports_tsv = os.path.join(ROOT, "analysis", "6r45_1_imports.tsv")
    out_dir = os.path.join(ROOT, "src", "gen")
    os.makedirs(out_dir, exist_ok=True)

    buf = open(app_path, "rb").read()
    img = e32image.parse(buf)
    h = img["header"]
    code = img["code"]
    base = h["code_base"]
    text_size = h["text_size"]
    relocs = set(o for o, _ in img["code_relocs"])

    stub_to_idx, iat_meta = load_stubs(imports_tsv, code, base, text_size)
    switch_tables, table_words, case_targets = find_switch_tables(code, base, relocs)
    roots, cfgs = discover_functions(code, base, h, relocs, stub_to_idx, switch_tables, table_words, case_targets)

    root_set = set(roots)
    total_ins = sum(len(v) for v in cfgs.values())
    print(f"Discovered {len(roots)} functions covering {total_ins} instructions, {len(switch_tables)} switch tables, {len(stub_to_idx)} import stubs")

    def write_if_changed(path, content):
        if os.path.exists(path):
            with open(path, "r") as rf:
                if rf.read() == content:
                    return
        with open(path, "w") as wf:
            wf.write(content)

    # Emit recomp.h
    buf_h = []
    buf_h.append("#ifndef SNAKES_RECOMP_H\n#define SNAKES_RECOMP_H\n#include \"../runtime/cpu.h\"\n\n")
    for r in roots:
        buf_h.append(f"void sub_{r:08X}(Cpu *cpu);\n")
    buf_h.append("\n/* Hybrid Phase 2 native hook declarations */\n")
    for _addr, hname in sorted(HOOKED_FUNCS.items()):
        buf_h.append(f"bool {hname}(Cpu *cpu);\n")
    buf_h.append("\n/* Phase 3 cleanly decompiled C modules */\n")
    buf_h.append("#include \"../decomp/decomp_hooks.h\"\n")
    buf_h.append("\n#endif\n")
    write_if_changed(os.path.join(out_dir, "recomp.h"), "".join(buf_h))

    # Emit recomp_00.c .. recomp_07.c (8 shards for fast parallel compilation)
    num_shards = 8
    chunk_size = (len(roots) + num_shards - 1) // num_shards
    unknown_list = []

    for shard in range(num_shards):
        shard_roots = roots[shard * chunk_size:(shard + 1) * chunk_size]
        path = os.path.join(out_dir, f"recomp_{shard:02d}.c")
        out = ["#include \"recomp.h\"\n\n"]
        for r in shard_roots:
            addrs = cfgs[r]
            addr_set = set(addrs)
            # Find which addresses actually need labels (branch targets + fallthrough gap targets + entry if not first)
            label_needed = set()
            if addrs and addrs[0] != r:
                label_needed.add(r)
            for idx_i, pc in enumerate(addrs):
                w, = struct.unpack_from("<I", code, pc - base)
                if pc in switch_tables:
                    _, def_vma, cases = switch_tables[pc]
                    if def_vma in addr_set: label_needed.add(def_vma)
                    for c in cases:
                        if c in addr_set: label_needed.add(c)
                elif is_branch(w) and ((w >> 24) & 1) == 0:
                    tgt = branch_target(pc, w)
                    if tgt in addr_set:
                        label_needed.add(tgt)
                # Also check fallthrough across a literal pool / gap
                if (pc + 4) in addr_set and (idx_i + 1 >= len(addrs) or addrs[idx_i + 1] != pc + 4):
                    label_needed.add(pc + 4)
                if (pc + 8) in addr_set and (idx_i + 1 >= len(addrs) or addrs[idx_i + 1] != pc + 8):
                    label_needed.add(pc + 8)

            out.append(f"void sub_{r:08X}(Cpu *cpu) {{\n")
            if r in DECOMP_FUNCS:
                out.append(f"  if ({DECOMP_FUNCS[r]}(cpu)) return;\n")
                out.append("}\n\n")
                continue
            if r in HOOKED_FUNCS:
                out.append(f"  if ({HOOKED_FUNCS[r]}(cpu)) return;\n")
            out.append("  uint32_t * const r = cpu->r;\n")
            out.append("  const uint32_t _entry_lr = r[14]; (void)_entry_lr;\n")
            if addrs and addrs[0] != r:
                out.append(f"  goto L_{r:08X};\n")
            skip_next = False
            for idx_i, pc in enumerate(addrs):
                if skip_next:
                    skip_next = False
                    continue
                if pc in label_needed:
                    out.append(f"L_{pc:08X}:\n")
                off = pc - base
                w, = struct.unpack_from("<I", code, off)
                next_w = struct.unpack_from("<I", code, off + 4)[0] if (off + 4) < (CODE_END_VMA - base) else None
                lifted, consumed_next = lift_instruction(
                    pc, w, next_w, addr_set, root_set, stub_to_idx, switch_tables, unknown_list
                )
                for line in lifted:
                    out.append("  " + line + "\n")
                if consumed_next:
                    # Check if pc+4 is actually the next addr in addrs
                    if idx_i + 1 < len(addrs) and addrs[idx_i + 1] == pc + 4:
                        skip_next = True
                # Check if we need explicit jump to next sequential instruction (when addrs has a gap!)
                next_seq = pc + (8 if consumed_next else 4)
                # Determine if instruction falls through
                cond = w >> 28
                falls_through = True
                if pc in switch_tables:
                    falls_through = False
                elif not consumed_next:
                    if is_branch(w) and ((w >> 24) & 1) == 0 and cond == 0xE:
                        falls_through = False
                    elif is_bx(w) and cond == 0xE:
                        falls_through = False
                    elif (w & 0x0E108000) == 0x08108000 and cond == 0xE:
                        falls_through = False
                if falls_through:
                    next_in_list = addrs[idx_i + (2 if skip_next else 1)] if (idx_i + (2 if skip_next else 1)) < len(addrs) else None
                    if next_in_list != next_seq:
                        if next_seq in addr_set:
                            out.append(f"  goto L_{next_seq:08X};\n")
                        elif next_seq in stub_to_idx:
                            out.append(f"  hle_dispatch(cpu, {stub_to_idx[next_seq]}); return;\n")
                        elif next_seq in root_set:
                            out.append(f"  sub_{next_seq:08X}(cpu); return;\n")
                        else:
                            out.append(f"  recomp_call(cpu, 0x{next_seq:08X}u); return;\n")
            out.append("}\n\n")
        write_if_changed(path, "".join(out))

    # Emit recomp_dispatch.c + iat_names.h
    buf_d = []
    buf_d.append("#include \"recomp.h\"\n#include <stdio.h>\n#include <stdlib.h>\n\n")
    buf_d.append("void hle_thunk_dispatch(Cpu *cpu, uint32_t addr);\n\n")
    buf_d.append("void recomp_call(Cpu *cpu, uint32_t addr) {\n")
    buf_d.append("  cpu->calls++;\n")
    buf_d.append("  if (addr >= HLE_THUNK_BASE && addr < HLE_THUNK_END) {\n")
    buf_d.append("    hle_thunk_dispatch(cpu, addr);\n")
    buf_d.append("    return;\n")
    buf_d.append("  }\n")
    buf_d.append("  switch (addr) {\n")
    for r in roots:
        buf_d.append(f"    case 0x{r:08X}u: sub_{r:08X}(cpu); return;\n")
    for svma, iat_idx in sorted(stub_to_idx.items()):
        buf_d.append(f"    case 0x{svma:08X}u: hle_dispatch(cpu, {iat_idx}); return;\n")
    buf_d.append("    default:\n")
    buf_d.append("      fprintf(stderr, \"[RECOMP FATAL] unlifted call target 0x%08X (lr=0x%08X r0=0x%08X)\\n\", addr, cpu->r[14], cpu->r[0]);\n")
    buf_d.append("      abort();\n")
    buf_d.append("  }\n")
    buf_d.append("}\n")
    write_if_changed(os.path.join(out_dir, "recomp_dispatch.c"), "".join(buf_d))

    buf_i = []
    buf_i.append("#ifndef SNAKES_IAT_TABLE_H\n#define SNAKES_IAT_TABLE_H\n\n")
    buf_i.append(f"#define IAT_COUNT {len(iat_meta)}\n\n")
    buf_i.append("typedef struct IatEntry { const char *dll; int ordinal; const char *name; } IatEntry;\n")
    buf_i.append("static const IatEntry g_iat_table[IAT_COUNT] = {\n")
    for idx, dll, ord_n, _m, dem in iat_meta:
        esc = dem.replace("\\", "\\\\").replace("\"", "\\\"")
        buf_i.append(f"  {{ \"{dll}\", {ord_n}, \"{esc}\" }}, /* {idx} */\n")
    buf_i.append("};\n\n#endif\n")
    write_if_changed(os.path.join(out_dir, "iat_table.h"), "".join(buf_i))

    print(f"Generated {num_shards} C shards + dispatch table in src/gen/")
    print(f"Unknown instructions encountered: {len(unknown_list)}")
    for pc, w, tag in unknown_list[:20]:
        print(f"  {pc:#010x}: {w:08x} ({tag})")


if __name__ == "__main__":
    main()
