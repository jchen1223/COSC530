/*
 * test_part5.cpp : self-checking tests for Part V (execute stage), one section per rubric category.
 *
 * Put this file in your tests/ folder. Build from the PROJECT ROOT (the folder containing execute/, decode/, ...):
 *
 *   g++ -std=c++20 -Wall -Wextra tests/test_part5.cpp execute/execute.cpp decode/decode.cpp \
 *       fetch/fetch.cpp memory/memory.cpp registers/registers.cpp branchpredictor/branchpredictor.cpp -o test_part5
 *   ./test_part5
 *
 * Categories are switched on as you finish them. Add the flag when you reach that step:
 *   (no flags)         -> B, C, D       (work with the code you have today)
 *   -DHAVE_E           -> + E           (after ExecuteStage takes the MEM/WB latch in its constructor)
 *   -DHAVE_WB_BYPASS   -> + the "producer 3 instructions earlier" test (decode bypass from writeback)
 *   -DHAVE_F           -> + F           (load-use stall in decode; fetch.falling_edge(stall,...) exists)
 *   -DHAVE_G           -> + G           (branch resolution; fetch predicts; execute.redirect() exists)
 */

// g++ -std=c++20 -Wall -Wextra tests/test_part5.cpp execute/execute.cpp decode/decode.cpp fetch/fetch.cpp memory/memory.cpp registers/registers.cpp branchpredictor/branchpredictor.cpp -o tests/test_part5
#include <cstdio>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "../memory/memory.hpp"
#include "../fetch/fetch.hpp"
#include "../decode/decode.hpp"
#include "../execute/execute.hpp"

using namespace std;

// the tiny assembler below has helpers that only some categories use
#pragma GCC diagnostic ignored "-Wunused-function"

// ------------------------------------------------------------------ reporting
struct Tally { int pass = 0; int fail = 0; };
static map<string, Tally> tally;
static string gCat = "?";

static void check(bool ok, const string& name) {
    Tally& t = tally[gCat];
    if (ok) { t.pass++; }
    else    { t.fail++; printf("  FAIL [%s] %s\n", gCat.c_str(), name.c_str()); }
}
static void checkEq(const string& name, uint32_t got, uint32_t expected) {
    bool ok = (got == expected);
    Tally& t = tally[gCat];
    if (ok) { t.pass++; }
    else    { t.fail++; printf("  FAIL [%s] %s: got 0x%08X, expected 0x%08X\n", gCat.c_str(), name.c_str(), got, expected); }
}
static void flagsEq(const string& name, const AluFlags& f, int n, int z, int c, int v) {
    bool ok = (f.n == (n != 0) && f.z == (z != 0) && f.c == (c != 0) && f.v == (v != 0));
    Tally& t = tally[gCat];
    if (ok) { t.pass++; }
    else    { t.fail++; printf("  FAIL [%s] %s: NZCV got %d%d%d%d, expected %d%d%d%d\n", gCat.c_str(), name.c_str(),
                               f.n, f.z, f.c, f.v, n, z, c, v); }
}

// ------------------------------------------------------------------ tiny assembler
static uint32_t Ityp(uint32_t op, uint32_t f3, uint32_t rd, uint32_t rs1, int32_t imm) {
    return (static_cast<uint32_t>(imm & 0xFFF) << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | op;
}
static uint32_t Rtyp(uint32_t f7, uint32_t rs2, uint32_t rs1, uint32_t f3, uint32_t rd) {
    return (f7 << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12) | (rd << 7) | 0x33;
}
static uint32_t addi(int rd, int rs, int imm)  { return Ityp(0x13, 0, rd, rs, imm); }
static uint32_t slti(int rd, int rs, int imm)  { return Ityp(0x13, 2, rd, rs, imm); }
static uint32_t sltiu(int rd, int rs, int imm) { return Ityp(0x13, 3, rd, rs, imm); }
static uint32_t lw(int rd, int rs, int imm)    { return Ityp(0x03, 2, rd, rs, imm); }
static uint32_t jalr(int rd, int rs, int imm)  { return Ityp(0x67, 0, rd, rs, imm); }
static uint32_t nop()                          { return addi(0, 0, 0); }
static uint32_t add(int rd, int a, int b)      { return Rtyp(0x00, b, a, 0, rd); }
static uint32_t slt(int rd, int a, int b)      { return Rtyp(0x00, b, a, 2, rd); }
static uint32_t sltu(int rd, int a, int b)     { return Rtyp(0x00, b, a, 3, rd); }
static uint32_t mulx(int f3, int rd, int a, int b) { return Rtyp(0x01, b, a, f3, rd); }
static uint32_t lui(int rd, uint32_t imm20)    { return (imm20 << 12) | (rd << 7) | 0x37; }
static uint32_t sw(int rs2, int rs1, int imm) {
    return (((imm >> 5) & 0x7F) << 25) | (rs2 << 20) | (rs1 << 15) | (2 << 12) | ((imm & 0x1F) << 7) | 0x23;
}
static uint32_t br(int f3, int rs1, int rs2, int imm) {
    return (((imm >> 12) & 1) << 31) | (((imm >> 5) & 0x3F) << 25) | (rs2 << 20) | (rs1 << 15) | (f3 << 12)
         | (((imm >> 1) & 0xF) << 8) | (((imm >> 11) & 1) << 7) | 0x63;
}
static uint32_t jal(int rd, int imm) {
    return (((imm >> 20) & 1) << 31) | (((imm >> 1) & 0x3FF) << 21) | (((imm >> 11) & 1) << 20)
         | (((imm >> 12) & 0xFF) << 12) | (rd << 7) | 0x6F;
}

// ------------------------------------------------------------------ one instruction through decode -> execute
// Sets registers, runs ONE instruction through decode and execute (no fetch), returns execute's output latch.
#ifdef HAVE_E
static Instruction gNoMemwb;   // an empty MEM/WB latch: nothing in flight to forward from
#define MAKE_EXEC(name, h, bp) ExecuteStage name(h, bp, gNoMemwb)
#else
#define MAKE_EXEC(name, h, bp) ExecuteStage name(h, bp)
#endif

static Instruction decodeExecute(uint32_t inst, vector<pair<int, uint32_t>> regs, bool* parked = nullptr) {
    Config cfg;
    Hart h(cfg, 0);
    BranchPredictor bp(cfg.bp, cfg.bpD);
    for (auto& r : regs) h.registers.write(r.first, r.second);
    DecodeStage d(h, cfg);
    MAKE_EXEC(e, h, bp);
    Instruction in;
    in.inst = inst;
    in.pc = 0;
    d.rising_edge(in);
    d.falling_edge();
    if (parked) *parked = h.parked;
    e.rising_edge(d.output());
    e.falling_edge();
    return e.output();
}

// ================================================================== CATEGORY B : ALU operations
static void testB() {
    gCat = "B";
    checkEq("add 2+3", alu(AluOp::Add, 2, 3).result, 5);
    checkEq("sub 3-5", alu(AluOp::Sub, 3, 5).result, 0xFFFFFFFE);
    checkEq("mul low 32 (-1*-1)", alu(AluOp::Mul, 0xFFFFFFFF, 0xFFFFFFFF).result, 1);
    checkEq("mul overflow low bits", alu(AluOp::Mul, 0x10000, 0x10000).result, 0);

    checkEq("div -7/2 truncates toward zero", alu(AluOp::Div, static_cast<uint32_t>(-7), 2).result, static_cast<uint32_t>(-3));
    checkEq("divu 0xFFFFFFFF/2", alu(AluOp::DivU, 0xFFFFFFFF, 2).result, 0x7FFFFFFF);
    checkEq("rem -7%2 sign follows dividend", alu(AluOp::Rem, static_cast<uint32_t>(-7), 2).result, static_cast<uint32_t>(-1));
    checkEq("remu 7%4", alu(AluOp::RemU, 7, 4).result, 3);

    checkEq("div by zero", alu(AluOp::Div, 7, 0).result, 0xFFFFFFFF);
    checkEq("divu by zero", alu(AluOp::DivU, 7, 0).result, 0xFFFFFFFF);
    checkEq("rem by zero returns dividend", alu(AluOp::Rem, 7, 0).result, 7);
    checkEq("remu by zero returns dividend", alu(AluOp::RemU, 7, 0).result, 7);
    checkEq("div INT_MIN/-1", alu(AluOp::Div, 0x80000000, 0xFFFFFFFF).result, 0x80000000);
    checkEq("rem INT_MIN%-1", alu(AluOp::Rem, 0x80000000, 0xFFFFFFFF).result, 0);

    checkEq("sll by 31", alu(AluOp::LeftShift, 1, 31).result, 0x80000000);
    checkEq("sll by 32 masks to 0", alu(AluOp::LeftShift, 1, 32).result, 1);
    checkEq("srl by 31", alu(AluOp::RightShiftL, 0x80000000, 31).result, 1);
    checkEq("sra negative by 31", alu(AluOp::RightShiftA, 0x80000000, 31).result, 0xFFFFFFFF);
    checkEq("sra positive by 4", alu(AluOp::RightShiftA, 0x40000000, 4).result, 0x04000000);
    checkEq("sra vs srl differ", alu(AluOp::RightShiftA, 0xF0000000, 4).result, 0xFF000000);
    checkEq("or", alu(AluOp::Or, 0xF0F0, 0x0F00).result, 0xFFF0);
    checkEq("xor", alu(AluOp::Xor, 0xF0F0, 0xFF00).result, 0x0FF0);
    checkEq("and", alu(AluOp::And, 0xF0F0, 0xFF00).result, 0xF000);

    // the M-extension variants go through decode + execute (execute picks the variant from funct3)
    checkEq("MUL  -1*-1",        decodeExecute(mulx(0, 1, 2, 3), {{2, 0xFFFFFFFF}, {3, 0xFFFFFFFF}}).result, 1);
    checkEq("MULH -1*-1",        decodeExecute(mulx(1, 1, 2, 3), {{2, 0xFFFFFFFF}, {3, 0xFFFFFFFF}}).result, 0);
    checkEq("MULH min*min",      decodeExecute(mulx(1, 1, 2, 3), {{2, 0x80000000}, {3, 0x80000000}}).result, 0x40000000);
    checkEq("MULHSU -1*max",     decodeExecute(mulx(2, 1, 2, 3), {{2, 0xFFFFFFFF}, {3, 0xFFFFFFFF}}).result, 0xFFFFFFFF);
    checkEq("MULHSU 5*max",      decodeExecute(mulx(2, 1, 2, 3), {{2, 5},          {3, 0xFFFFFFFF}}).result, 4);
    checkEq("MULHU max*max",     decodeExecute(mulx(3, 1, 2, 3), {{2, 0xFFFFFFFF}, {3, 0xFFFFFFFF}}).result, 0xFFFFFFFE);
    checkEq("MULHU 2^31*2",      decodeExecute(mulx(3, 1, 2, 3), {{2, 0x80000000}, {3, 2}}).result, 1);
}

// ================================================================== CATEGORY C : NZCV, SLT, branch conditions
// funct3 values: BEQ 0, BNE 1, BLT 4, BGE 5, BLTU 6, BGEU 7
static bool branchTaken(int f3, uint32_t a, uint32_t b) {
    return evaluateBranch(static_cast<uint8_t>(f3), alu(AluOp::Sub, a, b).flags);
}
static void testC() {
    gCat = "C";
    flagsEq("3-5",              alu(AluOp::Sub, 3, 5).flags,                 1, 0, 0, 0);
    flagsEq("5-5",              alu(AluOp::Sub, 5, 5).flags,                 0, 1, 1, 0);
    flagsEq("0xFFFFFFFF-1",     alu(AluOp::Sub, 0xFFFFFFFF, 1).flags,        1, 0, 1, 0);
    flagsEq("INT_MIN-1 (V=1)",  alu(AluOp::Sub, 0x80000000, 1).flags,        0, 0, 1, 1);
    flagsEq("0-0xFFFFFFFF",     alu(AluOp::Sub, 0, 0xFFFFFFFF).flags,        0, 0, 0, 0);
    flagsEq("INT_MAX+1 (V=1)",  alu(AluOp::Add, 0x7FFFFFFF, 1).flags,        1, 0, 0, 1);
    flagsEq("-1+1 (carry out)", alu(AluOp::Add, 0xFFFFFFFF, 1).flags,        0, 1, 1, 0);

    // all six branch conditions, including the unsigned boundary at 0xFFFFFFFF
    check( branchTaken(0, 5, 5),                    "BEQ 5,5 taken");
    check(!branchTaken(0, 5, 6),                    "BEQ 5,6 not taken");
    check( branchTaken(1, 5, 6),                    "BNE 5,6 taken");
    check(!branchTaken(1, 5, 5),                    "BNE 5,5 not taken");
    check( branchTaken(4, 0xFFFFFFFF, 1),           "BLT -1,1 taken (signed)");
    check(!branchTaken(4, 1, 0xFFFFFFFF),           "BLT 1,-1 not taken");
    check(!branchTaken(5, 0xFFFFFFFF, 1),           "BGE -1,1 not taken");
    check( branchTaken(5, 1, 0xFFFFFFFF),           "BGE 1,-1 taken");
    check(!branchTaken(6, 0xFFFFFFFF, 1),           "BLTU max,1 not taken (unsigned)");
    check( branchTaken(6, 1, 0xFFFFFFFF),           "BLTU 1,max taken");
    check( branchTaken(7, 0xFFFFFFFF, 1),           "BGEU max,1 taken");
    check(!branchTaken(7, 1, 0xFFFFFFFF),           "BGEU 1,max not taken");
    check( branchTaken(4, 0x80000000, 1),           "BLT INT_MIN,1 taken (needs V)");
    check( branchTaken(5, 0x7FFFFFFF, 0xFFFFFFFF),  "BGE INT_MAX,-1 taken (needs V)");
    check( branchTaken(7, 5, 5),                    "BGEU equal taken");
    check(!branchTaken(6, 5, 5),                    "BLTU equal not taken");

    // set-less-than: result is 0/1 in bit 0, built from the flags
    checkEq("SLT  -1<1",         decodeExecute(slt(1, 2, 3),  {{2, 0xFFFFFFFF}, {3, 1}}).result, 1);
    checkEq("SLT  1<-1",         decodeExecute(slt(1, 2, 3),  {{2, 1}, {3, 0xFFFFFFFF}}).result, 0);
    checkEq("SLTU max<1",        decodeExecute(sltu(1, 2, 3), {{2, 0xFFFFFFFF}, {3, 1}}).result, 0);
    checkEq("SLTU 1<max",        decodeExecute(sltu(1, 2, 3), {{2, 1}, {3, 0xFFFFFFFF}}).result, 1);
    checkEq("SLTI  0<-1 signed", decodeExecute(slti(1, 2, -1),  {{2, 0}}).result, 0);
    checkEq("SLTIU 0<max",       decodeExecute(sltiu(1, 2, -1), {{2, 0}}).result, 1);
    checkEq("SUB is untouched by SLT logic", decodeExecute(Rtyp(0x20, 3, 2, 0, 1), {{2, 3}, {3, 5}}).result, 0xFFFFFFFE);
}

// ================================================================== CATEGORY D : load/store addresses
static void testD() {
    gCat = "D";
    Instruction o = decodeExecute(lw(5, 2, 8), {{2, 0x100}});
    checkEq("lw x5,8(x2)  address", o.result, 0x108);
    checkEq("lw rd kept", o.rd, 5);
    check(o.memop == 0b011, "lw memop = load word");

    o = decodeExecute(lw(5, 2, -4), {{2, 0x100}});
    checkEq("lw x5,-4(x2) address (negative offset is sign-extended)", o.result, 0xFC);

    o = decodeExecute(sw(3, 2, 12), {{2, 0x100}, {3, 0xDEADBEEF}});
    checkEq("sw x3,12(x2) address", o.result, 0x10C);
    checkEq("sw store value left intact in disp", o.disp, 0xDEADBEEF);
    checkEq("sw rd is 0 (no destination)", o.rd, 0);
    check(o.memop == 0b111, "sw memop = store word");

    o = decodeExecute(sw(3, 2, -8), {{2, 0x100}, {3, 7}});
    checkEq("sw x3,-8(x2) address", o.result, 0xF8);
    checkEq("sw negative offset keeps store value", o.disp, 7);

    // the ALU must not care which instruction it is: ADD of left and right, nothing else
    o = decodeExecute(lw(5, 2, 0), {{2, 0xFFFFFFF0}});
    checkEq("lw address wraps like 32-bit add", o.result, 0xFFFFFFF0);
}

// ================================================================== multi-stage pipeline harness (E, F, G)
#ifdef HAVE_E
struct Result { uint32_t x[32]; int stalls = 0; int redirects = 0; Memory* mem = nullptr; };
static void put(Memory& m, uint32_t a, uint32_t w) { for (int i = 0; i < 4; i++) m.writeByte(a + i, (w >> (8 * i)) & 0xFF); }
static uint32_t get(Memory& m, uint32_t a) { uint32_t w = 0; for (int i = 0; i < 4; i++) w |= uint32_t(m.readByte(a + i)) << (8 * i); return w; }
static bool tbIsLoad(uint8_t m) { return m != 0 && (m & 0b100) == 0; }

// Runs fetch -> decode -> execute for a number of cycles. The harness itself plays the MEMORY stage (lw/sw only)
// and the WRITEBACK stage (writes the register file on the FALLING edge), since those stages don't exist yet.
static Result run(vector<uint32_t> prog, int cycles = 40, function<void(Memory&)> init = nullptr) {
    Config cfg;
    Memory& mem = *new Memory(4096);
    for (uint32_t i = 0; i < 4096; i++) mem.writeByte(i, 0);
    for (size_t i = 0; i < prog.size(); i++) put(mem, static_cast<uint32_t>(i * 4), prog[i]);
    if (init) init(mem);

    Hart h(cfg, 0);
    h.pc = 0;
    BranchPredictor bp(cfg.bp, cfg.bpD);
    Instruction memwb, memwbNext;            // MEM/WB latch ("current") and its "next" buffer
    FetchStage f(h, mem, bp);
    DecodeStage d(h, cfg);
    ExecuteStage e(h, bp, memwb);
#ifdef HAVE_WB_BYPASS
    d.setWritebackLatch(&memwb);
#endif
    Result r;
    r.mem = &mem;
    for (int c = 0; c < cycles; c++) {
        // ---- rising edge: every stage reads only "current" latches
        f.rising_edge();
        d.rising_edge(f.output());
        e.rising_edge(d.output());
        memwbNext = e.output();              // stand-in MEMORY stage
        if (tbIsLoad(memwbNext.memop))      memwbNext.result = get(mem, memwbNext.result);
        else if (memwbNext.memop & 0b100)      put(mem, memwbNext.result, memwbNext.disp);

        // ---- falling edge
        bool redirect = false, stall = false;
        uint32_t target = 0;
#ifdef HAVE_G
        redirect = e.redirect();
        target = e.redirectTarget();
#endif
#ifdef HAVE_F
        stall = d.stalled() && !redirect;
#endif
        if (redirect) r.redirects++;
        if (stall) r.stalls++;
        h.registers.write(memwb.rd, memwb.result);     // stand-in WRITEBACK stage
#if defined(HAVE_F) || defined(HAVE_G)
        f.falling_edge(stall, redirect, target);
        d.falling_edge(redirect);
#else
        f.falling_edge();
        d.falling_edge();
#endif
        e.falling_edge();
        memwb = memwbNext;
    }
    for (int i = 0; i < 32; i++) r.x[i] = h.registers.read(i);
    return r;
}

// ================================================================== CATEGORY E : operand forwarding
static void testE() {
    gCat = "E";
    Result r;
    r = run({addi(5, 0, 7), addi(6, 5, 1)});                  checkEq("producer 1 ahead (EX/MEM)", r.x[6], 8);
    r = run({addi(5, 0, 7), nop(), addi(6, 5, 1)});           checkEq("producer 2 ahead (MEM/WB)", r.x[6], 8);
#ifdef HAVE_WB_BYPASS
    r = run({addi(5, 0, 7), nop(), nop(), addi(6, 5, 1)});    checkEq("producer 3 ahead (writeback bypass)", r.x[6], 8);
#endif
    r = run({addi(5, 0, 1), addi(5, 0, 2), addi(6, 5, 0)});   checkEq("two producers: nearest wins", r.x[6], 2);
    r = run({addi(0, 0, 5), addi(6, 0, 0)});                  checkEq("x0 never forwarded", r.x[6], 0);
    r = run({addi(5, 0, 7), addi(6, 7, 1)});                  checkEq("different register: no false forward", r.x[6], 1);
    r = run({addi(5, 0, 3), addi(6, 0, 4), add(7, 5, 6)});    checkEq("both operands forwarded (dist 2 and 1)", r.x[7], 7);
    r = run({addi(5, 0, 3), add(6, 5, 5)});                   checkEq("same register used twice", r.x[6], 6);
    r = run({addi(5, 0, 42), sw(5, 0, 0x80)});                checkEq("store VALUE forwarded into disp", get(*r.mem, 0x80), 42);
    r = run({addi(5, 0, 3), lui(6, 0x28)});                   checkEq("LUI: immediate bits are not mistaken for rs1", r.x[6], 0x28000);
    r = run({addi(5, 0, 3), addi(6, 5, 0), addi(7, 6, 0), addi(8, 7, 0)});
    checkEq("dependency chain", r.x[8], 3);
}
#endif

#ifdef HAVE_F
// ================================================================== CATEGORY F : load-use stall
static void testF() {
    gCat = "F";
    auto seed = [](Memory& m) { put(m, 0x100, 99); };
    Result r = run({lw(5, 0, 0x100), addi(6, 5, 1), addi(8, 8, 1)}, 40, seed);
    checkEq("load-use delivers the loaded value", r.x[6], 100);
    checkEq("exactly one stall cycle", r.stalls, 1);
    checkEq("nothing dropped or duplicated (x8 incremented once)", r.x[8], 1);

    r = run({lw(5, 0, 0x100), nop(), addi(6, 5, 1)}, 40, seed);
    checkEq("one instruction between: no stall", r.stalls, 0);
    checkEq("one instruction between: value correct", r.x[6], 100);

    r = run({lw(5, 0, 0x100), add(6, 0, 5)}, 40, seed);
    checkEq("load-use through rs2", r.x[6], 99);

    r = run({lw(5, 0, 0x100), lui(6, 0x28)}, 40, seed);
    checkEq("no false stall when LUI bits look like rs1", r.stalls, 0);

    r = run({lw(5, 0, 0x100), sw(5, 0, 0x80)}, 40, seed);
    checkEq("load then store the loaded value (rs2 use)", get(*r.mem, 0x80), 99);
}
#endif

#ifdef HAVE_G
// ================================================================== CATEGORY G : branch resolution
static void testG() {
    gCat = "G";
    Result r;
    r = run({addi(5, 0, 1), br(0, 0, 0, 12), addi(5, 0, 99), addi(5, 0, 98), addi(6, 0, 5)});
    checkEq("mispredicted taken branch: IF and ID both squashed (x5 untouched)", r.x[5], 1);
    checkEq("mispredicted taken branch: lands on target", r.x[6], 5);
    checkEq("exactly one redirect", r.redirects, 1);

    r = run({addi(5, 0, 1), addi(6, 0, 1), br(1, 5, 6, 12), addi(7, 0, 99), addi(7, 0, 98), addi(9, 0, 5)});
    checkEq("correctly predicted not-taken: no redirect", r.redirects, 0);
    checkEq("correctly predicted not-taken: fall-through ran", r.x[7], 98);

    r = run({addi(5, 0, 1), addi(6, 0, 1), br(0, 5, 6, 12), addi(7, 0, 99), addi(7, 0, 98), addi(9, 0, 5)});
    checkEq("condition uses forwarded operands: skipped", r.x[7], 0);
    checkEq("condition uses forwarded operands: target", r.x[9], 5);

    r = run({addi(5, 0, 3), addi(5, 5, -1), br(1, 5, 0, -4), addi(6, 0, 7)});
    checkEq("loop counts down to 0", r.x[5], 0);
    checkEq("loop falls through", r.x[6], 7);
    checkEq("loop mispredicts 3 times (2-bit shift register, default 0)", r.redirects, 3);

    r = run({jal(1, 8), addi(5, 0, 99), addi(6, 0, 5)});
    checkEq("jal link address", r.x[1], 4);
    checkEq("jal skips", r.x[5], 0);
    checkEq("jal target ran", r.x[6], 5);
    checkEq("jal predicted taken: no bubble", r.redirects, 0);

    r = run({addi(2, 0, 16), jalr(1, 2, 0), addi(5, 0, 99), addi(5, 0, 98), addi(6, 0, 5)});
    checkEq("jalr link address", r.x[1], 8);
    checkEq("jalr squashes wrong path", r.x[5], 0);
    checkEq("jalr target (forwarded rs1)", r.x[6], 5);

    r = run({br(0, 0, 0, 16), 0, 0, 0, addi(6, 0, 5)});
    checkEq("wrong-path illegal instruction does not park the HART", r.x[6], 5);
}
#endif

int main() {
    testB();
    testC();
    testD();
#ifdef HAVE_E
    testE();
#endif
#ifdef HAVE_F
    testF();
#endif
#ifdef HAVE_G
    testG();
#endif
    printf("\n=== Part V test summary ===\n");
    int totalFail = 0;
    const char* cats = "BCDEFG";
    for (const char* c = cats; *c; c++) {
        string k(1, *c);
        auto it = tally.find(k);
        if (it == tally.end()) { printf("  Category %s: (not enabled yet)\n", k.c_str()); continue; }
        printf("  Category %s: %d/%d passed\n", k.c_str(), it->second.pass, it->second.pass + it->second.fail);
        totalFail += it->second.fail;
    }
    printf(totalFail ? "\n%d FAILURE(S)\n" : "\nALL ENABLED CATEGORIES PASS\n", totalFail);
    return totalFail ? 1 : 0;
}