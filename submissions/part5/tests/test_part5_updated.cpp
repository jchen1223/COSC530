/*
* Part V (Execute) test driver.
*
* Part 1: unit tests that call alu() / evaluateBranch() directly (every AluOp, divide-by-zero,
*         signed overflow, shift masking, NZCV flags, and the six branch conditions at the
*         0xFFFFFFFF unsigned boundary).
* Part 2: small RISC-V programs run through the real fetch -> decode -> execute stages, wired
*         together the way the final machine will be. Fetch/decode/execute are the real code under test.
*         The memory and writeback stages do not exist yet, so a minimal stand-in (below) provides the
*         MEM/WB latch, loads/stores and register writes.
*
* Programs are built with tiny encoder helpers so no RISC-V toolchain is needed.
*/

// g++ -std=c++23 -Wall -Wextra tests/test_part5_updated.cpp config/config.cpp registers/registers.cpp memory/memory.cpp fetch/fetch.cpp decode/decode.cpp execute/execute.cpp branchpredictor/branchpredictor.cpp -o test_runner
// ./test_runner

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "../config/config.hpp"
#include "../registers/registers.hpp"
#include "../memory/memory.hpp"
#include "../fetch/fetch.hpp"
#include "../decode/decode.hpp"
#include "../execute/execute.hpp"
#include "../branchpredictor/branchpredictor.hpp"
#include "../pipeline/hazard.hpp"

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, msg) do { \
    g_checks++; \
    if (!(cond)) { g_failures++; std::printf("  FAIL: %s  (line %d)\n", msg, __LINE__); } \
} while (0)

#define CHECK_EQ(actual, expected, msg) do { \
    g_checks++; \
    uint32_t a_ = static_cast<uint32_t>(actual); uint32_t e_ = static_cast<uint32_t>(expected); \
    if (a_ != e_) { g_failures++; \
        std::printf("  FAIL: %s: got 0x%08X expected 0x%08X  (line %d)\n", msg, a_, e_, __LINE__); } \
} while (0)

/* ---------------------------------------------------------------------------------------------
 * Instruction encoders
 * ------------------------------------------------------------------------------------------- */
static uint32_t encR(uint32_t f7, uint32_t rs2, uint32_t rs1, uint32_t f3, uint32_t rd, uint32_t op) {
    return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}
static uint32_t encI(int32_t imm, uint32_t rs1, uint32_t f3, uint32_t rd, uint32_t op) {
    return ((static_cast<uint32_t>(imm) & 0xFFFu) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}
static uint32_t encS(int32_t imm, uint32_t rs2, uint32_t rs1, uint32_t f3) {
    uint32_t i = static_cast<uint32_t>(imm);
    return (((i >> 5) & 0x7Fu) << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | ((i & 0x1Fu) << 7) | 0x23;
}
static uint32_t encB(int32_t imm, uint32_t rs2, uint32_t rs1, uint32_t f3) {
    uint32_t i = static_cast<uint32_t>(imm);
    return (((i >> 12) & 1u) << 31) | (((i >> 5) & 0x3Fu) << 25) | (rs2 << 20) | (rs1 << 15) |
           (f3 << 12) | (((i >> 1) & 0xFu) << 8) | (((i >> 11) & 1u) << 7) | 0x63;
}
static uint32_t encJ(int32_t imm, uint32_t rd) {
    uint32_t i = static_cast<uint32_t>(imm);
    return (((i >> 20) & 1u) << 31) | (((i >> 1) & 0x3FFu) << 21) | (((i >> 11) & 1u) << 20) |
           (((i >> 12) & 0xFFu) << 12) | (rd << 7) | 0x6F;
}

static uint32_t ADDI(uint32_t rd, uint32_t rs1, int32_t imm) { return encI(imm, rs1, 0, rd, 0x13); }
static uint32_t SLTI(uint32_t rd, uint32_t rs1, int32_t imm) { return encI(imm, rs1, 2, rd, 0x13); }
static uint32_t SLTIU(uint32_t rd, uint32_t rs1, int32_t imm) { return encI(imm, rs1, 3, rd, 0x13); }
static uint32_t ADD(uint32_t rd, uint32_t rs1, uint32_t rs2) { return encR(0x00, rs2, rs1, 0, rd, 0x33); }
static uint32_t SUB(uint32_t rd, uint32_t rs1, uint32_t rs2) { return encR(0x20, rs2, rs1, 0, rd, 0x33); }
static uint32_t SLT(uint32_t rd, uint32_t rs1, uint32_t rs2) { return encR(0x00, rs2, rs1, 2, rd, 0x33); }
static uint32_t SLTU(uint32_t rd, uint32_t rs1, uint32_t rs2) { return encR(0x00, rs2, rs1, 3, rd, 0x33); }
static uint32_t MUL(uint32_t rd, uint32_t rs1, uint32_t rs2) { return encR(0x01, rs2, rs1, 0, rd, 0x33); }
static uint32_t MULH(uint32_t rd, uint32_t rs1, uint32_t rs2) { return encR(0x01, rs2, rs1, 1, rd, 0x33); }
static uint32_t MULHSU(uint32_t rd, uint32_t rs1, uint32_t rs2) { return encR(0x01, rs2, rs1, 2, rd, 0x33); }
static uint32_t MULHU(uint32_t rd, uint32_t rs1, uint32_t rs2) { return encR(0x01, rs2, rs1, 3, rd, 0x33); }
static uint32_t LW(uint32_t rd, uint32_t rs1, int32_t imm) { return encI(imm, rs1, 2, rd, 0x03); }
static uint32_t SW(uint32_t rs2, uint32_t rs1, int32_t imm) { return encS(imm, rs2, rs1, 2); }
static uint32_t BEQ(uint32_t rs1, uint32_t rs2, int32_t imm) { return encB(imm, rs2, rs1, 0); }
static uint32_t BNE(uint32_t rs1, uint32_t rs2, int32_t imm) { return encB(imm, rs2, rs1, 1); }
static uint32_t BLT(uint32_t rs1, uint32_t rs2, int32_t imm) { return encB(imm, rs2, rs1, 4); }
static uint32_t BGE(uint32_t rs1, uint32_t rs2, int32_t imm) { return encB(imm, rs2, rs1, 5); }
static uint32_t BLTU(uint32_t rs1, uint32_t rs2, int32_t imm) { return encB(imm, rs2, rs1, 6); }
static uint32_t BGEU(uint32_t rs1, uint32_t rs2, int32_t imm) { return encB(imm, rs2, rs1, 7); }
static uint32_t JAL(uint32_t rd, int32_t imm) { return encJ(imm, rd); }
static uint32_t JALR(uint32_t rd, uint32_t rs1, int32_t imm) { return encI(imm, rs1, 0, rd, 0x67); }
// jal x0, 0 : jump to itself. Used as a "halt" so the program parks harmlessly at the end.
static uint32_t HALT() { return JAL(0, 0); }

/* ---------------------------------------------------------------------------------------------
 * Part 1: ALU unit tests
 * ------------------------------------------------------------------------------------------- */
static void testAlu() {
    std::printf("[ALU] core operations\n");

    CHECK_EQ(alu(AluOp::Add, 2, 3).result, 5, "add");
    CHECK_EQ(alu(AluOp::Add, 0xFFFFFFFFu, 1).result, 0, "add wraps");
    CHECK_EQ(alu(AluOp::Sub, 2, 3).result, 0xFFFFFFFFu, "sub negative");
    CHECK_EQ(alu(AluOp::Mul, 0x10000u, 0x10000u).result, 0, "mul keeps low 32 bits");
    CHECK_EQ(alu(AluOp::Mul, 0xFFFFFFFFu, 0xFFFFFFFFu).result, 1, "mul (-1*-1)");

    // division: signed vs unsigned, truncation toward zero, divide-by-zero, INT_MIN / -1
    CHECK_EQ(alu(AluOp::Div, static_cast<uint32_t>(-7), 2).result, static_cast<uint32_t>(-3), "div -7/2 = -3");
    CHECK_EQ(alu(AluOp::Rem, static_cast<uint32_t>(-7), 2).result, static_cast<uint32_t>(-1), "rem -7%2 = -1");
    CHECK_EQ(alu(AluOp::DivU, 0xFFFFFFFEu, 2).result, 0x7FFFFFFFu, "divu");
    CHECK_EQ(alu(AluOp::RemU, 0xFFFFFFFFu, 10).result, 5, "remu");
    CHECK_EQ(alu(AluOp::Div, 5, 0).result, 0xFFFFFFFFu, "div by zero = -1");
    CHECK_EQ(alu(AluOp::DivU, 5, 0).result, 0xFFFFFFFFu, "divu by zero = all ones");
    CHECK_EQ(alu(AluOp::Rem, 5, 0).result, 5, "rem by zero = dividend");
    CHECK_EQ(alu(AluOp::RemU, 5, 0).result, 5, "remu by zero = dividend");
    CHECK_EQ(alu(AluOp::Div, 0x80000000u, 0xFFFFFFFFu).result, 0x80000000u, "INT_MIN / -1 = INT_MIN");
    CHECK_EQ(alu(AluOp::Rem, 0x80000000u, 0xFFFFFFFFu).result, 0, "INT_MIN % -1 = 0");

    // shifts: amount masked to 5 bits, arithmetic vs logical right
    CHECK_EQ(alu(AluOp::LeftShift, 1, 4).result, 16, "sll");
    CHECK_EQ(alu(AluOp::LeftShift, 1, 33).result, 2, "sll masks amount to 5 bits (33 -> 1)");
    CHECK_EQ(alu(AluOp::RightShiftL, 0x80000000u, 4).result, 0x08000000u, "srl");
    CHECK_EQ(alu(AluOp::RightShiftA, 0x80000000u, 4).result, 0xF8000000u, "sra keeps sign");
    CHECK_EQ(alu(AluOp::RightShiftA, 0x40000000u, 4).result, 0x04000000u, "sra positive");
    CHECK_EQ(alu(AluOp::RightShiftL, 0x80000000u, 32).result, 0x80000000u, "srl masks amount (32 -> 0)");

    CHECK_EQ(alu(AluOp::Or, 0xF0F0u, 0x0FF0u).result, 0xFFF0u, "or");
    CHECK_EQ(alu(AluOp::Xor, 0xF0F0u, 0x0FF0u).result, 0xFF00u, "xor");
    CHECK_EQ(alu(AluOp::And, 0xF0F0u, 0x0FF0u).result, 0x00F0u, "and");

    std::printf("[ALU] NZCV flags\n");
    {
        AluOutput o = alu(AluOp::Add, 0x7FFFFFFFu, 1);
        CHECK(o.flags.n && o.flags.v && !o.flags.c && !o.flags.z, "add 0x7FFFFFFF+1: N=1 V=1 C=0 Z=0");
        o = alu(AluOp::Add, 0xFFFFFFFFu, 1);
        CHECK(o.flags.z && o.flags.c && !o.flags.n && !o.flags.v, "add -1+1: Z=1 C=1");
        o = alu(AluOp::Sub, 5, 5);
        CHECK(o.flags.z && o.flags.c && !o.flags.n && !o.flags.v, "sub equal: Z=1, C=1 (no borrow)");
        o = alu(AluOp::Sub, 0, 1);
        CHECK(o.flags.n && !o.flags.c && !o.flags.z && !o.flags.v, "sub 0-1: N=1, C=0 (borrow)");
        o = alu(AluOp::Sub, 0x80000000u, 1);
        CHECK(o.flags.v && !o.flags.n && o.flags.c, "sub INT_MIN-1: V=1");
        o = alu(AluOp::Sub, 0x7FFFFFFFu, 0xFFFFFFFFu);
        CHECK(o.flags.v && o.flags.n && !o.flags.c, "sub INT_MAX-(-1): V=1 N=1 C=0");
    }

    // The six branch conditions, checked against plain C++ comparisons over interesting operand pairs
    // (including both sides of the signed and unsigned boundaries).
    std::printf("[ALU] six branch conditions over boundary values\n");
    const uint32_t vals[] = {0u, 1u, 2u, 0x7FFFFFFFu, 0x80000000u, 0x80000001u, 0xFFFFFFFEu, 0xFFFFFFFFu};
    int bad = 0;
    for (uint32_t a : vals) {
        for (uint32_t b : vals) {
            AluFlags f = alu(AluOp::Sub, a, b).flags;
            int32_t sa = static_cast<int32_t>(a), sb = static_cast<int32_t>(b);
            if (evaluateBranch(0, f) != (a == b)) bad++;
            if (evaluateBranch(1, f) != (a != b)) bad++;
            if (evaluateBranch(4, f) != (sa < sb)) bad++;
            if (evaluateBranch(5, f) != (sa >= sb)) bad++;
            if (evaluateBranch(6, f) != (a < b)) bad++;
            if (evaluateBranch(7, f) != (a >= b)) bad++;
        }
    }
    CHECK_EQ(bad, 0, "all six branch conditions agree with C++ comparisons");
    CHECK(!evaluateBranch(6, alu(AluOp::Sub, 0xFFFFFFFFu, 1).flags), "BLTU 0xFFFFFFFF < 1 is false");
    CHECK(evaluateBranch(7, alu(AluOp::Sub, 0xFFFFFFFFu, 1).flags), "BGEU 0xFFFFFFFF >= 1 is true");
    CHECK(evaluateBranch(4, alu(AluOp::Sub, 0xFFFFFFFFu, 1).flags), "BLT -1 < 1 is true");
}

/* ---------------------------------------------------------------------------------------------
 * Part 2: pipeline harness (real fetch/decode/execute + minimal MEM/WB stand-in)
 * ------------------------------------------------------------------------------------------- */
struct Pipe {
    Config cfg;
    Memory mem;
    Hart hart;
    BranchPredictor bp;
    Instruction memwb;        // MEM/WB latch (current)
    Instruction memwbNext;    // MEM/WB latch (next)
    FetchStage fetch;
    DecodeStage decode;
    ExecuteStage exec;

    int redirects = 0;
    int stalls = 0;

    Pipe(const std::vector<uint32_t>& program, uint32_t memSize = 1024, uint32_t bpRows = 64, uint32_t bpDefault = 0)
        : cfg(makeCfg(memSize, bpRows, bpDefault)),
          mem(cfg.mem),
          hart(cfg, 0),
          bp(cfg.bp, cfg.bpD),
          fetch(hart, mem, bp),
          decode(hart, cfg),
          exec(hart, bp, memwb) {
        // memory is deliberately uninitialised by the machine, so zero it here for deterministic tests
        for (uint32_t i = 0; i < mem.size(); i++) mem.writeByte(i, 0);
        for (size_t i = 0; i < program.size(); i++) writeWord(static_cast<uint32_t>(i * 4), program[i]);
        hart.pc = 0;
        decode.setWriteback(&memwb);
    }

    static Config makeCfg(uint32_t memSize, uint32_t bpRows, uint32_t bpDefault) {
        Config c;
        c.mem = memSize;
        c.bp = bpRows;
        c.bpD = bpDefault;
        return c;
    }

    void writeWord(uint32_t addr, uint32_t w) {
        for (int i = 0; i < 4; i++) mem.writeByte(addr + i, static_cast<uint8_t>((w >> (8 * i)) & 0xFF));
    }
    uint32_t readWord(uint32_t addr) const {
        uint32_t w = 0;
        for (int i = 0; i < 4; i++) w |= static_cast<uint32_t>(mem.readByte(addr + i)) << (8 * i);
        return w;
    }
    uint32_t reg(uint32_t i) const { return hart.registers.read(i); }

    // One clock tick: every stage's rising edge reads only "current" latches, then every falling edge latches.
    void cycle() {
        // ---- rising edge (compute) ----
        exec.rising_edge(decode.output());
        decode.rising_edge(fetch.output());
        fetch.rising_edge();

        // stand-in MEM stage: takes what execute latched last cycle (EX/MEM) and, for a load, fetches the value
        memwbNext = exec.output();
        if (isLoadMemop(memwbNext.memop)) {
            uint32_t addr = memwbNext.result;
            uint32_t size = memwbNext.memop & 0x3;   // 01 byte, 10 half, 11 word
            uint32_t v = 0;
            for (uint32_t i = 0; i < (size == 1 ? 1u : size == 2 ? 2u : 4u); i++)
                v |= static_cast<uint32_t>(mem.readByte(addr + i)) << (8 * i);
            memwbNext.result = v;   // (only LW is used by these tests, so no sign handling needed)
        }

        // ---- falling edge (latch) ----
        bool redirect = exec.redirecting();
        bool stall = decode.stalled();
        if (redirect) redirects++;
        if (stall) stalls++;

        // stand-in store: performed by the MEM stage for the instruction sitting in EX/MEM
        const Instruction& exmem = exec.output();
        if (isStoreMemop(exmem.memop)) {
            uint32_t size = exmem.memop & 0x3;
            for (uint32_t i = 0; i < (size == 1 ? 1u : size == 2 ? 2u : 4u); i++)
                mem.writeByte(exmem.result + i, static_cast<uint8_t>((exmem.disp >> (8 * i)) & 0xFF));
        }

        // stand-in writeback: register file is written on the falling edge from the MEM/WB latch
        if (memwb.rd != 0) hart.registers.write(memwb.rd, memwb.result);

        uint32_t target = exec.redirectTarget();
        decode.falling_edge(redirect);                       // squash ID/EX on a mispredict
        fetch.falling_edge(stall, redirect, target);         // squash IF/ID + redirect, or freeze on a stall
        exec.falling_edge();
        memwb = memwbNext;
    }

    void run(int cycles) { for (int i = 0; i < cycles; i++) cycle(); }
};

static void testForwarding() {
    std::printf("[PIPE] operand forwarding\n");

    // distance 1 (EX/MEM) and distance 2 (MEM/WB) in the same instruction
    {
        Pipe p({ADDI(1, 0, 5), ADDI(2, 1, 3), ADD(3, 1, 2), HALT()});
        p.run(20);
        CHECK_EQ(p.reg(1), 5, "x1");
        CHECK_EQ(p.reg(2), 8, "dist-1 forward: addi x2,x1,3");
        CHECK_EQ(p.reg(3), 13, "dist-2 + dist-1 forward: add x3,x1,x2");
        CHECK_EQ(p.stalls, 0, "no stalls for ALU-to-ALU");
    }
    // distance 3: the consumer is in decode while the producer is in writeback
    {
        Pipe p({ADDI(4, 0, 1), ADDI(5, 0, 2), ADDI(6, 0, 3), ADD(7, 4, 4), HALT()});
        p.run(20);
        CHECK_EQ(p.reg(7), 2, "dist-3 (decode bypass from MEM/WB): add x7,x4,x4");
    }
    // nearest producer wins when two in-flight instructions write the same register
    {
        Pipe p({ADDI(1, 0, 1), ADDI(1, 0, 2), ADDI(2, 1, 0), HALT()});
        p.run(20);
        CHECK_EQ(p.reg(2), 2, "EX/MEM (newer) beats MEM/WB (older)");
    }
    // x0 is never forwarded
    {
        Pipe p({ADDI(0, 0, 5), ADD(1, 0, 0), HALT()});
        p.run(20);
        CHECK_EQ(p.reg(0), 0, "x0 stays 0");
        CHECK_EQ(p.reg(1), 0, "x0 not forwarded: add x1,x0,x0");
    }
    // SLT/SLTU/MUL* resolved through funct3 (SLT/SLTU share Sub, MUL* share Mul)
    {
        Pipe p({ADDI(1, 0, -1), ADDI(2, 0, 1),
                SLT(3, 1, 2), SLTU(4, 1, 2), SLTI(5, 1, 0), SLTIU(6, 1, -1),
                MUL(7, 1, 1), MULH(8, 1, 1), MULHU(9, 1, 1), MULHSU(10, 1, 1), SUB(11, 1, 2), HALT()});
        p.run(40);
        CHECK_EQ(p.reg(3), 1, "slt  -1 < 1");
        CHECK_EQ(p.reg(4), 0, "sltu 0xFFFFFFFF < 1");
        CHECK_EQ(p.reg(5), 1, "slti -1 < 0");
        CHECK_EQ(p.reg(6), 0, "sltiu 0xFFFFFFFF < 0xFFFFFFFF");
        CHECK_EQ(p.reg(7), 1, "mul");
        CHECK_EQ(p.reg(8), 0, "mulh (-1*-1)>>32");
        CHECK_EQ(p.reg(9), 0xFFFFFFFEu, "mulhu");
        CHECK_EQ(p.reg(10), 0xFFFFFFFFu, "mulhsu");
        CHECK_EQ(p.reg(11), 0xFFFFFFFEu, "sub");
    }
}

static void testLoadUse() {
    std::printf("[PIPE] load-use hazard\n");
    // lw immediately followed by its consumer: exactly one stall, and the value arrives via MEM/WB
    {
        Pipe p({ADDI(1, 0, 256), ADDI(2, 0, 77), SW(2, 1, 0), LW(3, 1, 0), ADD(4, 3, 3), HALT()});
        p.run(30);
        CHECK_EQ(p.reg(3), 77, "lw value");
        CHECK_EQ(p.reg(4), 154, "load-use: add x4,x3,x3 sees the loaded value");
        CHECK_EQ(p.stalls, 1, "exactly one stall cycle");
    }
    // one independent instruction between load and use: no stall needed, forwarded from MEM/WB
    {
        Pipe p({ADDI(1, 0, 256), ADDI(2, 0, 9), SW(2, 1, 0), LW(5, 1, 0), ADDI(6, 0, 1), ADD(7, 5, 5), HALT()});
        p.run(30);
        CHECK_EQ(p.reg(7), 18, "load then 1 filler then use");
        CHECK_EQ(p.stalls, 0, "no stall when the use is two instructions after the load");
    }
    // store whose data comes from the preceding load (rs2 of a store is a source too)
    {
        Pipe p({ADDI(1, 0, 256), ADDI(2, 0, 55), SW(2, 1, 0), LW(3, 1, 0), SW(3, 1, 4), HALT()});
        p.run(30);
        CHECK_EQ(p.readWord(260), 55, "sw x3 right after lw x3 stores the loaded value");
        CHECK_EQ(p.stalls, 1, "one stall for load -> store-data");
    }
}

static void testBranches() {
    std::printf("[PIPE] branch resolution\n");

    // taken branch with the default prediction (not taken): mispredict, squash, redirect.
    // x2 is produced one instruction before the beq, so the condition needs forwarded operands.
    {
        Pipe p({ADDI(1, 0, 1), ADDI(2, 0, 1), BEQ(1, 2, 12),   // 8: beq -> 20
                ADDI(5, 0, 99), ADDI(6, 0, 99),                // wrong path
                ADDI(7, 0, 7), HALT()});
        p.run(30);
        CHECK_EQ(p.reg(5), 0, "wrong-path instruction 1 squashed");
        CHECK_EQ(p.reg(6), 0, "wrong-path instruction 2 squashed");
        CHECK_EQ(p.reg(7), 7, "correct target executed");
        CHECK_EQ(p.redirects, 1, "exactly one misprediction");
    }
    // not-taken branch with the default prediction (not taken): no bubble, fall-through runs
    {
        Pipe p({ADDI(1, 0, 1), ADDI(2, 0, 2), BEQ(1, 2, 12), ADDI(5, 0, 5), ADDI(6, 0, 6), HALT()});
        p.run(30);
        CHECK_EQ(p.reg(5), 5, "fall-through 1");
        CHECK_EQ(p.reg(6), 6, "fall-through 2");
        CHECK_EQ(p.redirects, 0, "correct prediction costs no redirect");
    }
    // predictor learning: 9 taken + 1 not-taken. history 00 -> mispredict, 01 -> mispredict, 11 -> predicted
    // taken from then on, then the final not-taken is mispredicted: 3 mispredictions total.
    {
        Pipe p({ADDI(1, 0, 0), ADDI(2, 0, 10), ADDI(1, 1, 1), BNE(1, 2, -4), ADDI(3, 0, 1), HALT()});
        p.run(120);
        CHECK_EQ(p.reg(1), 10, "loop counter");
        CHECK_EQ(p.reg(3), 1, "fell out of the loop exactly once");
        CHECK_EQ(p.redirects, 3, "2 warm-up mispredictions + 1 at loop exit");
    }
    // all six conditions through the pipeline, on both sides of the signed/unsigned boundary
    {
        Pipe p({ADDI(1, 0, -1), ADDI(2, 0, 1),
                BLTU(1, 2, 8),  ADDI(5, 0, 1), // not taken (0xFFFFFFFF !< 1)  -> x5 = 1 runs
                BLT(1, 2, 8),   ADDI(6, 0, 99),// taken      (-1 < 1)          -> x6 skipped
                BGEU(1, 2, 8),  ADDI(8, 0, 99),// taken      (0xFFFFFFFF >= 1) -> x8 skipped
                BGE(1, 2, 8),   ADDI(9, 0, 1), // not taken  (-1 >= 1 false)   -> x9 = 1 runs
                HALT()});
        p.run(60);
        CHECK_EQ(p.reg(5), 1, "bltu not taken");
        CHECK_EQ(p.reg(6), 0, "blt taken");
        CHECK_EQ(p.reg(8), 0, "bgeu taken");
        CHECK_EQ(p.reg(9), 1, "bge not taken");
    }
    // a fetch fault on the wrong path (fetching past the end of a tiny RAM) must not park the HART
    {
        std::vector<uint32_t> prog(16, 0);          // 64 bytes of RAM
        prog[0] = ADDI(3, 3, 1);                    // 0:  x3++
        prog[1] = JAL(0, 56);                       // 4:  -> 60 (predicted correctly, no redirect)
        prog[15] = BEQ(0, 0, -60);                  // 60: always taken -> 0, predicted not-taken at first
        Pipe p(prog, 64);
        p.run(80);
        CHECK(!p.hart.parked, "wrong-path fetch fault was undone by the redirect");
        CHECK(p.reg(3) >= 3, "loop kept running");
    }
}

static void testJumps() {
    std::printf("[PIPE] JAL / JALR\n");
    // JAL is predicted taken by fetch, so a correct prediction costs no bubble and writes the link register
    {
        Pipe p({JAL(1, 12), ADDI(5, 0, 99), ADDI(5, 0, 99), ADDI(7, 0, 7), HALT()});
        p.run(20);
        CHECK_EQ(p.reg(1), 4, "jal link = pc + 4");
        CHECK_EQ(p.reg(5), 0, "skipped instructions never ran");
        CHECK_EQ(p.reg(7), 7, "jal target ran");
        CHECK_EQ(p.redirects, 0, "JAL correctly predicted: no redirect");
    }
    // JALR: fetch cannot know the target, so it always redirects. The base register is forwarded
    // and bit 0 of the target is cleared (21 -> 20).
    {
        Pipe p({ADDI(2, 0, 21), JALR(1, 2, 0), ADDI(5, 0, 99), ADDI(5, 0, 99), ADDI(5, 0, 99), ADDI(7, 0, 7), HALT()});
        p.run(30);
        CHECK_EQ(p.reg(1), 8, "jalr link = pc + 4");
        CHECK_EQ(p.reg(5), 0, "wrong path squashed");
        CHECK_EQ(p.reg(7), 7, "jalr landed on target & ~1");
        CHECK_EQ(p.redirects, 1, "JALR redirects once");
    }
}

int main() {
    testAlu();
    testForwarding();
    testLoadUse();
    testBranches();
    testJumps();

    std::printf("\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}