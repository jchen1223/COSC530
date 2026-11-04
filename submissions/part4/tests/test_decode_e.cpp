/*
* Unit tests for Category E: ALU operation decode, memop, and the -m / -a disable paths.
* Build and run (from /project):
*   g++ -std=c++23 -Wall -Wextra tests/test_decode_e.cpp decode/decode.cpp registers/registers.cpp -o test_decode_e
*   ./test_decode_e
*/

#include <cstdint>
#include <iostream>
#include "../decode/decode.hpp"

using namespace std;

static int checks = 0;
static int failures = 0;

#define CHECK(cond, label) \
    do { checks++; if (!(cond)) { failures++; cout << "FAIL: " << label << endl; } } while (0)

// ---- encoders (so the hex is built, not typed) ----
static uint32_t enc_R(uint32_t f7, uint32_t rs2, uint32_t rs1, uint32_t f3, uint32_t rd, uint32_t op) {
    return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}
static uint32_t enc_I(uint32_t imm, uint32_t rs1, uint32_t f3, uint32_t rd, uint32_t op) {
    return ((imm & 0xFFF) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}
static uint32_t enc_S(uint32_t f3) {          // sw/sh/sb a1, 0(a0)
    return (11u << 20) | (10u << 15) | (f3 << 12) | 0x23;
}
static uint32_t enc_B(uint32_t f3) {          // b?? a0, a1, +8
    return (11u << 20) | (10u << 15) | (f3 << 12) | 0x463;
}

struct Out { bool illegal; uint32_t aluop; uint32_t memop; };

static Out run(const Config& cfg, uint32_t word) {
    Hart hart(cfg, 0);
    DecodeStage decode(hart, cfg);
    Instruction in;
    in.inst = word;
    decode.rising_edge(in);
    decode.falling_edge();
    bool ill = hart.parked && hart.parkReason == ParkReason::IllegalInstruction;
    return {ill, decode.output().aluop, decode.output().memop};
}

static uint32_t A(AluOp o) { return static_cast<uint32_t>(o); }

static void expectOp(const Config& cfg, uint32_t word, AluOp op, const char* label) {
    Out o = run(cfg, word);
    CHECK(!o.illegal, label << " must be legal");
    CHECK(o.aluop == A(op), label << " wrong aluop");
}
static void expectIllegal(const Config& cfg, uint32_t word, const char* label) {
    CHECK(run(cfg, word).illegal, label << " must be illegal");
}

int main() {
    Config cfg;                         // m = on, a = on

    // ---- OP, funct7 = 0x00 ----
    expectOp(cfg, enc_R(0, 12, 11, 0, 10, 0x33), AluOp::Add,         "add");
    expectOp(cfg, enc_R(0, 12, 11, 1, 10, 0x33), AluOp::LeftShift,   "sll");
    expectOp(cfg, enc_R(0, 12, 11, 2, 10, 0x33), AluOp::Sub,         "slt");
    expectOp(cfg, enc_R(0, 12, 11, 3, 10, 0x33), AluOp::Sub,         "sltu");
    expectOp(cfg, enc_R(0, 12, 11, 4, 10, 0x33), AluOp::Xor,         "xor");
    expectOp(cfg, enc_R(0, 12, 11, 5, 10, 0x33), AluOp::RightShiftL, "srl");
    expectOp(cfg, enc_R(0, 12, 11, 6, 10, 0x33), AluOp::Or,          "or");
    expectOp(cfg, enc_R(0, 12, 11, 7, 10, 0x33), AluOp::And,         "and");

    // ---- funct7 collisions: ADD/SUB, SRL/SRA ----
    expectOp(cfg, enc_R(0x20, 12, 11, 0, 10, 0x33), AluOp::Sub,         "sub");
    expectOp(cfg, enc_R(0x20, 12, 11, 5, 10, 0x33), AluOp::RightShiftA, "sra");
    expectIllegal(cfg, enc_R(0x20, 12, 11, 1, 10, 0x33), "sll with funct7=0x20");
    expectIllegal(cfg, enc_R(0x10, 12, 11, 0, 10, 0x33), "add with funct7=0x10");

    // ---- M extension ----
    expectOp(cfg, enc_R(1, 12, 11, 0, 10, 0x33), AluOp::Mul,  "mul");
    expectOp(cfg, enc_R(1, 12, 11, 4, 10, 0x33), AluOp::Div,  "div");
    expectOp(cfg, enc_R(1, 12, 11, 5, 10, 0x33), AluOp::DivU, "divu");
    expectOp(cfg, enc_R(1, 12, 11, 6, 10, 0x33), AluOp::Rem,  "rem");
    expectOp(cfg, enc_R(1, 12, 11, 7, 10, 0x33), AluOp::RemU, "remu");
    expectIllegal(cfg, enc_R(1, 12, 11, 1, 10, 0x33), "mulh (not in ALU table)");
    expectIllegal(cfg, enc_R(1, 12, 11, 2, 10, 0x33), "mulhsu (not in ALU table)");
    expectIllegal(cfg, enc_R(1, 12, 11, 3, 10, 0x33), "mulhu (not in ALU table)");

    // ---- -m off: every M op illegal, base ops unaffected ----
    Config noM; noM.m = false;
    for (uint32_t f3 = 0; f3 < 8; f3++)
        expectIllegal(noM, enc_R(1, 12, 11, f3, 10, 0x33), "M op with -m off");
    expectOp(noM, enc_R(0, 12, 11, 0, 10, 0x33), AluOp::Add, "add with -m off");

    // ---- OP-IMM ----
    expectOp(cfg, enc_I(100, 6, 0, 5, 0x13), AluOp::Add, "addi");
    expectOp(cfg, enc_I(100, 6, 2, 5, 0x13), AluOp::Sub, "slti");
    expectOp(cfg, enc_I(100, 6, 3, 5, 0x13), AluOp::Sub, "sltiu");
    expectOp(cfg, enc_I(100, 6, 4, 5, 0x13), AluOp::Xor, "xori");
    expectOp(cfg, enc_I(100, 6, 6, 5, 0x13), AluOp::Or,  "ori");
    expectOp(cfg, enc_I(100, 6, 7, 5, 0x13), AluOp::And, "andi");
    expectOp(cfg, enc_I(5, 2, 1, 1, 0x13),         AluOp::LeftShift,   "slli");
    expectOp(cfg, enc_I(5, 2, 5, 1, 0x13),         AluOp::RightShiftL, "srli");
    expectOp(cfg, enc_I(0x400 | 5, 2, 5, 1, 0x13), AluOp::RightShiftA, "srai");   // the SRA/SRL collision
    expectIllegal(cfg, enc_I(0x400 | 5, 2, 1, 1, 0x13), "slli with bit 30 set");
    expectIllegal(cfg, enc_I(0x200 | 5, 2, 5, 1, 0x13), "srli with funct7=0x10");

    // ---- LOAD: forced to Add, memop = 0b0XX ----
    const struct { uint32_t f3; uint32_t memop; const char* name; } loads[] = {
        {0, 0b001, "lb"}, {1, 0b010, "lh"}, {2, 0b011, "lw"}, {4, 0b001, "lbu"}, {5, 0b010, "lhu"}};
    for (auto& l : loads) {
        Out o = run(cfg, enc_I(0, 10, l.f3, 11, 0x03));
        CHECK(!o.illegal && o.aluop == A(AluOp::Add), l.name << " aluop must be Add");
        CHECK(o.memop == l.memop, l.name << " wrong memop");
    }
    expectIllegal(cfg, enc_I(0, 10, 3, 11, 0x03), "load funct3=3 (ld)");
    expectIllegal(cfg, enc_I(0, 10, 6, 11, 0x03), "load funct3=6 (lwu)");

    // ---- STORE: forced to Add, memop = 0b1XX ----
    const struct { uint32_t f3; uint32_t memop; const char* name; } stores[] = {
        {0, 0b101, "sb"}, {1, 0b110, "sh"}, {2, 0b111, "sw"}};
    for (auto& s : stores) {
        Out o = run(cfg, enc_S(s.f3));
        CHECK(!o.illegal && o.aluop == A(AluOp::Add), s.name << " aluop must be Add");
        CHECK(o.memop == s.memop, s.name << " wrong memop");
    }
    expectIllegal(cfg, enc_S(3), "store funct3=3 (sd)");

    // ---- BRANCH: Sub, no memop ----
    for (uint32_t f3 : {0u, 1u, 4u, 5u, 6u, 7u}) {
        Out o = run(cfg, enc_B(f3));
        CHECK(!o.illegal && o.aluop == A(AluOp::Sub) && o.memop == 0, "branch funct3=" << f3);
    }
    expectIllegal(cfg, enc_B(2), "branch funct3=2");
    expectIllegal(cfg, enc_B(3), "branch funct3=3");

    // ---- JALR / LUI / AUIPC / JAL ----
    expectOp(cfg, 0x00008067, AluOp::Add, "jalr (ret)");
    expectIllegal(cfg, enc_I(0, 1, 1, 0, 0x67), "jalr with funct3=1");
    expectOp(cfg, 0x000012B7, AluOp::Add, "lui");
    expectOp(cfg, 0x000FE117, AluOp::Add, "auipc");
    expectOp(cfg, 0x0040006F, AluOp::Add, "jal");

    // ---- SYSTEM ----
    expectOp(cfg, 0x00000073, AluOp::Add, "ecall");
    // EBREAK: valid but not covered by this assignment. The TA said to treat it as a NOP.
    {
        Hart hart(cfg, 0);
        DecodeStage decode(hart, cfg);
        Instruction in;
        in.inst = 0x00100073;
        in.pc = 0x40;
        decode.rising_edge(in);
        decode.falling_edge();
        CHECK(!hart.parked, "ebreak must not park the HART");
        CHECK(decode.output().inst == 0x00000013, "ebreak decodes to a NOP");
        CHECK(decode.output().rd == 0, "ebreak writes no register");
        CHECK(decode.output().pc == 0x40, "ebreak keeps its pc");
    }
    expectIllegal(cfg, 0x00200073, "SYSTEM with funct12 = 2");   // neighbors of ECALL/EBREAK stay illegal
    expectIllegal(cfg, 0x000000F3, "ecall encoding with rd != 0");
    expectOp(cfg, enc_R(0x09, 11, 10, 0, 0, 0x73), AluOp::Add, "sfence.vma a0, a1");
    expectIllegal(cfg, enc_R(0x09, 11, 10, 0, 5, 0x73), "sfence.vma with rd != 0");
    for (uint32_t f3 : {1u, 2u, 3u, 5u, 6u, 7u})
        expectOp(cfg, enc_I(0xC00, 0, f3, 10, 0x73), AluOp::Add, "csr op");
    expectIllegal(cfg, enc_I(0xC00, 0, 4, 10, 0x73), "SYSTEM funct3=4");

    // ---- AMO and -a off ----
    uint32_t amoswap = enc_R(0x04, 11, 12, 2, 10, 0x2F);
    expectOp(cfg, amoswap, AluOp::Add, "amoswap.w");
    Config noA; noA.a = false;
    expectIllegal(noA, amoswap, "amoswap with -a off");
    expectOp(noA, enc_R(0, 12, 11, 0, 10, 0x33), AluOp::Add, "add with -a off");
    expectIllegal(cfg, enc_R(0x04, 11, 12, 3, 10, 0x2F), "amo with funct3=3");

    // ---- SFENCE.VMA operands (the Category D patch): both are register reads ----
    {
        Hart hart(cfg, 0);
        hart.registers.write(10, 0x1000);
        hart.registers.write(11, 0x77);
        DecodeStage decode(hart, cfg);
        Instruction in;
        in.inst = enc_R(0x09, 11, 10, 0, 0, 0x73);
        decode.rising_edge(in);
        decode.falling_edge();
        CHECK(decode.output().left == 0x1000, "sfence.vma left = rs1 value");
        CHECK(decode.output().right == 0x77, "sfence.vma right = rs2 value");
    }

    // ---- AMO funct5 validation ----
    for (uint32_t f5 : {0x00u, 0x01u, 0x04u, 0x08u, 0x0Cu, 0x10u, 0x14u, 0x18u, 0x1Cu, 0x03u})
        expectOp(cfg, enc_R(f5 << 2, 11, 12, 2, 10, 0x2F), AluOp::Add, "valid amo funct5");
    expectOp(cfg, enc_R((0x00u << 2) | 0x3, 11, 12, 2, 10, 0x2F), AluOp::Add, "amoadd with aq+rl set");
    expectOp(cfg, enc_R(0x02u << 2, 0, 12, 2, 10, 0x2F), AluOp::Add, "lr.w (rs2 = 0)");
    expectIllegal(cfg, enc_R(0x02u << 2, 5, 12, 2, 10, 0x2F), "lr.w with rs2 != 0");
    expectIllegal(cfg, enc_R(0x05u << 2, 11, 12, 2, 10, 0x2F), "amo with invalid funct5");

    if (failures == 0) {
        cout << "All " << checks << " checks passed." << endl;
        return 0;
    }
    cout << failures << " of " << checks << " checks FAILED." << endl;
    return 1;
}