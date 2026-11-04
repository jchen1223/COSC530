/*
* Unit tests for Category F: LUI, AUIPC, JAL, JALR special cases and PC-relative setup.
* Build and run (from /project):
*   g++ -std=c++23 -Wall -Wextra tests/test_decode_f.cpp decode/decode.cpp registers/registers.cpp -o test_decode_f
*   ./test_decode_f
*/

#include <cstdint>
#include <iostream>
#include "../decode/decode.hpp"

using namespace std;

static int checks = 0;
static int failures = 0;

#define CHECK_EQ(got, want, label) \
    do { checks++; if ((uint32_t)(got) != (uint32_t)(want)) { failures++; \
        cout << "FAIL: " << label << ": expected 0x" << hex << (uint32_t)(want) \
             << ", got 0x" << (uint32_t)(got) << dec << endl; } } while (0)

// ---- encoders ----
static uint32_t enc_U(uint32_t imm20, uint32_t rd, uint32_t op) {
    return (imm20 << 12) | (rd << 7) | op;
}
static uint32_t enc_I(uint32_t imm, uint32_t rs1, uint32_t f3, uint32_t rd, uint32_t op) {
    return ((imm & 0xFFF) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}
// JAL from a byte offset (must be even), using the spec's scrambled layout:
// imm[20|10:1|11|19:12] = inst[31|30:21|20|19:12]
static uint32_t enc_JAL(int32_t offset, uint32_t rd) {
    uint32_t o = static_cast<uint32_t>(offset);
    return (((o >> 20) & 0x1u)   << 31)
         | (((o >> 1)  & 0x3FFu) << 21)
         | (((o >> 11) & 0x1u)   << 20)
         | (((o >> 12) & 0xFFu)  << 12)
         | (rd << 7) | 0x6F;
}

// Run one instruction through a full rising + falling edge and return decode's output.
static Instruction run(Hart& hart, const Config& cfg, uint32_t word, uint32_t pc) {
    DecodeStage decode(hart, cfg);
    Instruction in;
    in.inst = word;
    in.pc = pc;
    decode.rising_edge(in);
    decode.falling_edge();
    return decode.output();
}

static void testLui(Hart& hart, const Config& cfg) {
    // lui t0, 1 : the upper immediate is added to 0, not to a register or the pc
    Instruction a = run(hart, cfg, enc_U(0x00001, 5, 0x37), 0x3000);
    CHECK_EQ(a.left, 0, "lui left = 0 (not the pc)");
    CHECK_EQ(a.right, 0x1000, "lui right = imm << 12");
    CHECK_EQ(a.rd, 5, "lui rd");
    CHECK_EQ(a.aluop, static_cast<uint32_t>(AluOp::Add), "lui aluop = Add");
    CHECK_EQ(a.left + a.right, 0x1000, "lui ALU result = imm");

    // largest immediate: no sign-extension surprise
    Instruction b = run(hart, cfg, enc_U(0xFFFFF, 1, 0x37), 0x10);
    CHECK_EQ(b.right, 0xFFFFF000u, "lui 0xFFFFF");
    Instruction c = run(hart, cfg, enc_U(0x80000, 1, 0x37), 0x10);
    CHECK_EQ(c.right, 0x80000000u, "lui 0x80000");
    CHECK_EQ(c.left, 0, "lui left stays 0");
}

static void testAuipc(Hart& hart, const Config& cfg) {
    // auipc sp, 0xfe at pc 0x2000: left must be 0x2000, NOT 0x2004 (rubric F2)
    Instruction a = run(hart, cfg, enc_U(0x000FE, 2, 0x17), 0x2000);
    CHECK_EQ(a.left, 0x2000, "auipc left = its own pc");
    CHECK_EQ(a.right, 0xFE000, "auipc right = imm << 12");
    CHECK_EQ(a.rd, 2, "auipc rd");
    CHECK_EQ(a.aluop, static_cast<uint32_t>(AluOp::Add), "auipc aluop = Add");
    CHECK_EQ(a.left + a.right, 0x000FE000 + 0x2000, "auipc ALU result = pc + imm");

    // the first instruction of stdio.elf
    Instruction b = run(hart, cfg, 0x000FE117, 0x24F0);
    CHECK_EQ(b.left, 0x24F0, "auipc at entry point uses 0x24F0");

    // pc 0 and a high pc
    CHECK_EQ(run(hart, cfg, enc_U(1, 3, 0x17), 0).left, 0, "auipc at pc 0");
    CHECK_EQ(run(hart, cfg, enc_U(1, 3, 0x17), 0xFFFFFFFC).left, 0xFFFFFFFCu, "auipc at high pc");

    // negative upper immediate: wraps correctly in 32 bits
    Instruction n = run(hart, cfg, enc_U(0xFFFFF, 3, 0x17), 0x100);
    CHECK_EQ(n.left + n.right, 0x100 - 0x1000, "auipc with 0xFFFFF is pc - 4096");
}

static void testJal(Hart& hart, const Config& cfg) {
    //const int32_t offsets[] = {4, -4, 2048, -2048, 4096, 0x7FFFE, -0x80000, 1048574, -1048576, 0x555554};
    const int32_t offsets[] = {4, -4, 2048, -2048, 4096, 0x7FFFE, -0x80000, 1048574, -1048576, 0x55554};
    for (int32_t off : offsets) {
        Instruction j = run(hart, cfg, enc_JAL(off, 1), 0x1000);
        CHECK_EQ(j.disp, static_cast<uint32_t>(off), "jal disp = offset " << off);
        CHECK_EQ(j.rd, 1, "jal rd = ra");
        CHECK_EQ(j.aluop, static_cast<uint32_t>(AluOp::Add), "jal aluop");
        CHECK_EQ(j.left, 0, "jal left unused");
        CHECK_EQ(j.right, 0, "jal right unused");
    }
    // the pc must travel with the instruction so a later stage can compute pc + offset
    Instruction j = run(hart, cfg, enc_JAL(8, 0), 0x1234);
    CHECK_EQ(j.pc, 0x1234, "jal keeps its own pc");
    // disp is the raw offset, not already added to the pc
    CHECK_EQ(j.disp, 8, "jal disp is not pc-relative yet");
    // j (jal x0, ...) discards the link
    CHECK_EQ(j.rd, 0, "jal x0 rd = 0");
}

static void testJalr(Hart& hart, const Config& cfg) {
    hart.registers.write(1, 0x2468);   // ra
    hart.registers.write(5, 0x3000);   // t0

    // ret = jalr x0, 0(ra): target comes from rs1, NOT from the pc (rubric F3)
    Instruction r = run(hart, cfg, 0x00008067, 0x500);
    CHECK_EQ(r.left, 0x2468, "jalr left = ra value");
    CHECK_EQ(r.right, 0, "jalr right = imm");
    CHECK_EQ(r.rd, 0, "ret rd = x0");
    CHECK_EQ(r.disp, 0, "jalr does not use disp");
    CHECK_EQ(r.aluop, static_cast<uint32_t>(AluOp::Add), "jalr aluop = Add");
    CHECK_EQ(r.left + r.right, 0x2468, "jalr target = rs1 + imm");

    // same instruction at a different pc gives the same operands (not PC-relative)
    Instruction r2 = run(hart, cfg, 0x00008067, 0x9000);
    CHECK_EQ(r2.left, 0x2468, "jalr operands don't depend on the pc");
    CHECK_EQ(r2.pc, 0x9000, "jalr keeps its own pc for the link value");

    // jalr ra, -4(t0): negative immediate sign-extended
    Instruction n = run(hart, cfg, enc_I(static_cast<uint32_t>(-4), 5, 0, 1, 0x67), 0x700);
    CHECK_EQ(n.left, 0x3000, "jalr t0 left");
    CHECK_EQ(n.right, 0xFFFFFFFCu, "jalr imm = -4");
    CHECK_EQ(n.left + n.right, 0x2FFC, "jalr target = t0 - 4");
    CHECK_EQ(n.rd, 1, "jalr rd = ra");

    // jalr with rs1 = x0: left must be 0
    CHECK_EQ(run(hart, cfg, enc_I(8, 0, 0, 1, 0x67), 0x700).left, 0, "jalr x0 base");

    // JALR must be classified as I-type, not J (rubric B3 and F3)
    CHECK_EQ(static_cast<uint32_t>(classify(0x00008067)), static_cast<uint32_t>(InstType::I), "jalr is I-type");
    CHECK_EQ(static_cast<uint32_t>(classify(enc_JAL(4, 0))), static_cast<uint32_t>(InstType::J), "jal is J-type");
}

int main() {
    Config cfg;
    Hart hart(cfg, 0);

    testLui(hart, cfg);
    testAuipc(hart, cfg);
    testJal(hart, cfg);
    testJalr(hart, cfg);

    if (failures == 0) {
        cout << "All " << checks << " checks passed." << endl;
        return 0;
    }
    cout << failures << " of " << checks << " checks FAILED." << endl;
    return 1;
}