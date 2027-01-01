/*
 * Clean-room C decompilation of Snakes (6r45_1.app) TScoreRecord
 * (0x1007D9FC..0x1007DD14, 11 functions).
 *
 * Layout (size 0x2CC):
 *   +0x000: uint32_t score          (primary score)
 *   +0x004: TBuf16<64> name         (size 0x88: len/max + 64 UTF-16 chars)
 *   +0x08C: uint32_t sub_scores[4]  (2x2 grid indexed by row*2 + col)
 *   +0x09C: TBuf16<64> sub_names[4] (4 * 0x88 = 0x220 bytes)
 *   +0x2BC: uint32_t sub_ranks[4]
 */
#include "score_record.h"
#include "../runtime/mem.h"

extern void recomp_call(Cpu *cpu, uint32_t addr);

#define IMP_TBUFBASE16_CTOR             0x10092E0Cu
#define IMP_TDES16_COPY                 0x10092F0Cu
#define IMP_TDES16_DELETE               0x1009325Cu
#define IMP_RWRITESTREAM_WRITE_U32_L    0x10093B3Cu
#define IMP_RWRITESTREAM_WRITE_DES_LEN  0x10093B4Cu
#define IMP_RWRITESTREAM_WRITE_DES      0x10093B5Cu
#define IMP_RREADSTREAM_READ_U32_L      0x10093B6Cu
#define IMP_RREADSTREAM_READ_DES_LEN    0x10093B7Cu

static void score_rec_clear_subs_impl(Cpu *cpu, uint32_t self) {
    for (uint32_t i = 0; i < 4; i++) {
        mem_w32(self + 0x8Cu + i * 4u, 0);
        cpu->r[0] = self + 0x9Cu + i * 0x88u;
        cpu->r[1] = 0;
        cpu->r[2] = 0x40;
        recomp_call(cpu, IMP_TDES16_DELETE);
        mem_w32(self + 0x2BCu + i * 4u, 0);
    }
}

/* 0x1007D9FC: TScoreRecord::TScoreRecord() */
bool decomp_score_rec_ctor_default(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    mem_w32(self, 0);
    cpu->r[0] = self + 4u;
    cpu->r[1] = 0x40;
    recomp_call(cpu, IMP_TBUFBASE16_CTOR);
    for (uint32_t i = 0; i < 4; i++) {
        cpu->r[0] = self + 0x9Cu + i * 0x88u;
        cpu->r[1] = 0x40;
        recomp_call(cpu, IMP_TBUFBASE16_CTOR);
    }
    score_rec_clear_subs_impl(cpu, self);
    cpu->r[0] = self;
    return true;
}

/* 0x1007DA4C: TScoreRecord::TScoreRecord(uint32_t score, const TDesC16 *name) */
bool decomp_score_rec_ctor(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t score = cpu->r[1];
    uint32_t name = cpu->r[2];

    cpu->r[0] = self + 4u;
    cpu->r[1] = 0x40;
    recomp_call(cpu, IMP_TBUFBASE16_CTOR);
    for (uint32_t i = 0; i < 4; i++) {
        cpu->r[0] = self + 0x9Cu + i * 0x88u;
        cpu->r[1] = 0x40;
        recomp_call(cpu, IMP_TBUFBASE16_CTOR);
    }
    mem_w32(self, score);
    if (name != 0) {
        cpu->r[0] = self + 4u;
        cpu->r[1] = name;
        recomp_call(cpu, IMP_TDES16_COPY);
    }
    score_rec_clear_subs_impl(cpu, self);
    cpu->r[0] = self;
    return true;
}

/* 0x1007DAB4: TScoreRecord::operator=(const TScoreRecord &other) */
bool decomp_score_rec_assign(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t other = cpu->r[1];
    mem_w32(self, mem_r32(other));
    cpu->r[0] = self + 4u;
    cpu->r[1] = other + 4u;
    recomp_call(cpu, IMP_TDES16_COPY);
    cpu->r[0] = self;
    return true;
}

/* 0x1007DAD8: TScoreRecord::Reset() */
bool decomp_score_rec_reset(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    mem_w32(self, 0);
    cpu->r[0] = self + 4u;
    cpu->r[1] = 0;
    cpu->r[2] = 0x40;
    recomp_call(cpu, IMP_TDES16_DELETE);
    score_rec_clear_subs_impl(cpu, self);
    return true;
}

/* 0x1007DB04: TScoreRecord::ClearSubRecords() */
bool decomp_score_rec_clear_subs(Cpu *cpu) {
    score_rec_clear_subs_impl(cpu, cpu->r[0]);
    return true;
}

/* 0x1007DB58: TScoreRecord::GetValue(int row, int col) */
bool decomp_score_rec_get_value(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t idx = cpu->r[2] + (cpu->r[1] << 1);
    cpu->r[0] = mem_r32(self + 0x8Cu + (idx << 2));
    return true;
}

/* 0x1007DB68: TScoreRecord::GetName(int row, int col) */
bool decomp_score_rec_get_name(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t idx = cpu->r[2] + (cpu->r[1] << 1);
    cpu->r[0] = self + 0x9Cu + idx * 0x88u;
    return true;
}

/* 0x1007DB80: TScoreRecord::GetRank(int row, int col) */
bool decomp_score_rec_get_rank(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t idx = cpu->r[2] + (cpu->r[1] << 1);
    cpu->r[0] = mem_r32(self + 0x2BCu + (idx << 2));
    return true;
}

/* 0x1007DB90: TScoreRecord::SetEntry(const TDesC16 &name, uint32_t score, uint32_t rank, int row, int col) */
bool decomp_score_rec_set_entry(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t name = cpu->r[1];
    uint32_t score = cpu->r[2];
    uint32_t rank = cpu->r[3];
    uint32_t row = mem_r32(cpu->r[13]);
    uint32_t col = mem_r32(cpu->r[13] + 4u);
    uint32_t idx = col + (row << 1);

    cpu->r[0] = self + 0x9Cu + idx * 0x88u;
    cpu->r[1] = name;
    recomp_call(cpu, IMP_TDES16_COPY);
    mem_w32(self + 0x8Cu + (idx << 2), score);
    mem_w32(self + 0x2BCu + (idx << 2), rank);
    return true;
}

/* 0x1007DBD8: TScoreRecord::ExternalizeL(RWriteStream &aStream) const */
bool decomp_score_rec_externalize_l(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t stream = cpu->r[1];

    cpu->r[0] = stream;
    cpu->r[1] = mem_r32(self);
    recomp_call(cpu, IMP_RWRITESTREAM_WRITE_U32_L);

    uint32_t name_len = mem_r32(self + 4u) & 0x0FFFFFFFu;
    cpu->r[0] = stream;
    cpu->r[1] = name_len;
    recomp_call(cpu, IMP_RWRITESTREAM_WRITE_U32_L);

    cpu->r[0] = stream;
    cpu->r[1] = self + 4u;
    cpu->r[2] = mem_r32(self + 4u) & 0x0FFFFFFFu;
    recomp_call(cpu, IMP_RWRITESTREAM_WRITE_DES_LEN);

    for (uint32_t i = 0; i < 4; i++) {
        cpu->r[0] = stream;
        cpu->r[1] = mem_r32(self + 0x8Cu + i * 4u);
        recomp_call(cpu, IMP_RWRITESTREAM_WRITE_U32_L);

        uint32_t sub_des = self + 0x9Cu + i * 0x88u;
        cpu->r[0] = stream;
        cpu->r[1] = mem_r32(sub_des) & 0x0FFFFFFFu;
        recomp_call(cpu, IMP_RWRITESTREAM_WRITE_U32_L);

        cpu->r[0] = stream;
        cpu->r[1] = sub_des;
        recomp_call(cpu, IMP_RWRITESTREAM_WRITE_DES);

        cpu->r[0] = stream;
        cpu->r[1] = mem_r32(self + 0x2BCu + i * 4u);
        recomp_call(cpu, IMP_RWRITESTREAM_WRITE_U32_L);
    }
    return true;
}

/* 0x1007DC80: TScoreRecord::InternalizeL(RReadStream &aStream) */
bool decomp_score_rec_internalize_l(Cpu *cpu) {
    uint32_t self = cpu->r[0];
    uint32_t stream = cpu->r[1];

    decomp_score_rec_reset(cpu);

    cpu->r[0] = stream;
    recomp_call(cpu, IMP_RREADSTREAM_READ_U32_L);
    mem_w32(self, cpu->r[0]);

    cpu->r[0] = stream;
    recomp_call(cpu, IMP_RREADSTREAM_READ_U32_L);
    uint32_t len = cpu->r[0];
    cpu->r[0] = stream;
    cpu->r[1] = self + 4u;
    cpu->r[2] = len;
    recomp_call(cpu, IMP_RREADSTREAM_READ_DES_LEN);

    for (uint32_t i = 0; i < 4; i++) {
        cpu->r[0] = stream;
        recomp_call(cpu, IMP_RREADSTREAM_READ_U32_L);
        mem_w32(self + 0x8Cu + i * 4u, cpu->r[0]);

        cpu->r[0] = stream;
        recomp_call(cpu, IMP_RREADSTREAM_READ_U32_L);
        uint32_t slen = cpu->r[0];
        cpu->r[0] = stream;
        cpu->r[1] = self + 0x9Cu + i * 0x88u;
        cpu->r[2] = slen;
        recomp_call(cpu, IMP_RREADSTREAM_READ_DES_LEN);

        cpu->r[0] = stream;
        recomp_call(cpu, IMP_RREADSTREAM_READ_U32_L);
        mem_w32(self + 0x2BCu + i * 4u, cpu->r[0]);
    }
    return true;
}
