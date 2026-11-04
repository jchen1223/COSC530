/*
* Unit tests for the decode stage, Categories A and B.
* Build and run (from /project):
*   g++ -std=c++23 -Wall -Wextra tests/test_decode.cpp decode/decode.cpp registers/registers.cpp -o test_decode
*   ./test_decode
*/

#include <cstdint>
#include <iostream>
#include <iomanip>
#include "../decode/decode.hpp"

using namespace std;

static int checks = 0;
static int failures = 0;

#define CHECK(cond, msg) \
    do { checks++; if (!(cond)) { failures++; cout << "FAIL: " << msg << endl; } } while (0)

static const char* typeName(InstType t) {
    switch (t) {
        case InstType::R: return "R";
        case InstType::I: return "I";
        case InstType::S: return "S";
        case InstType::B: return "B";
        case InstType::U: return "U";
        case InstType::J: return "J";
        case InstType::Illegal: return "Illegal";
    }
    return "?";
}

// ---------- Test 1: known real instruction encodings ----------
struct Case { uint32_t word; InstType expected; const char* label; };

static void testKnownEncodings() {
    const Case cases[] = {
        {0x00000013, InstType::I,       "addi x0, x0, 0 (NOP)"},
        {0x00052503, InstType::I,       "lw a0, 0(a0)"},
        {0x00008067, InstType::I,       "jalr x0, 0(ra)  (ret) must be I, not J"},
        {0x00000073, InstType::I,       "ecall"},
        {0xC0002573, InstType::I,       "csrr a0, cycle"},
        {0x00c58533, InstType::R,       "add a0, a1, a2"},
        {0x02c58533, InstType::R,       "mul a0, a1, a2"},
        {0x00b6252f, InstType::R,       "amoadd.w a0, a1, (a2)  opcode 0x2F"},
        {0x00a12023, InstType::S,       "sw a0, 0(sp)"},
        {0x00b50463, InstType::B,       "beq a0, a1, +8"},
        {0x000012b7, InstType::U,       "lui t0, 1"},
        {0x000fe117, InstType::U,       "auipc sp, 0xfe  (first inst of stdio.elf)"},
        {0x0040006f, InstType::J,       "jal x0, +4"},
        {0x00000000, InstType::Illegal, "all zeros"},
        {0xFFFFFFFF, InstType::Illegal, "opcode 0x7F"},
        {0x00000007, InstType::Illegal, "opcode 0x07 (LOAD-FP, unsupported)"},
        {0x0ff0000f, InstType::Illegal, "fence (0x0F) currently Illegal; change if your ELFs need it"},
    };
    for (const Case& c : cases) {
        InstType got = classify(c.word);
        CHECK(got == c.expected,
              c.label << ": expected " << typeName(c.expected) << ", got " << typeName(got));
    }
}

// ---------- Test 2: sweep all 128 opcodes ----------
// Re-states the spec's opcode table independently of classify().
static InstType expectedForOpcode(uint32_t op) {
    switch (op) {
        case 0x33: case 0x2F:                         return InstType::R;
        case 0x03: case 0x13: case 0x67: case 0x73:   return InstType::I;
        case 0x23:                                    return InstType::S;
        case 0x63:                                    return InstType::B;
        case 0x17: case 0x37:                         return InstType::U;
        case 0x6F:                                    return InstType::J;
        default:                                      return InstType::Illegal;
    }
}

static void testOpcodeSweep() {
    // Upper 25 bits must never change the classification (type comes from the opcode only).
    const uint32_t uppers[] = {0x00000000, 0xFFFFFF80, 0x12345680, 0xAAAAAA80};
    for (uint32_t op = 0; op < 128; op++) {
        for (uint32_t upper : uppers) {
            uint32_t word = (upper & ~0x7Fu) | op;
            InstType got = classify(word);
            CHECK(got == expectedForOpcode(op),
                  "opcode 0x" << hex << op << " with word 0x" << word << dec
                  << ": expected " << typeName(expectedForOpcode(op)) << ", got " << typeName(got));
        }
    }
}

// ---------- Test 3: stage latches only on the falling edge ----------
static void testTwoPhaseLatch() {
    Config cfg;
    Hart hart(cfg, 0);
    DecodeStage decode(hart, cfg);

    Instruction in;
    in.inst = 0x00c58533;   // add a0, a1, a2
    in.pc = 0x100;

    decode.rising_edge(in);
    CHECK(decode.output().inst == 0x00000013, "output() must not change on the rising edge");

    decode.falling_edge();
    CHECK(decode.output().inst == 0x00c58533, "output() must show the instruction after the falling edge");
    CHECK(decode.output().pc == 0x100, "pc must pass through decode unchanged");
    CHECK(!hart.parked, "a legal instruction must not park the HART");
}

// ---------- Test 4: illegal instruction parks on the falling edge ----------
static void testIllegalParks() {
    Config cfg;
    Hart hart(cfg, 0);
    DecodeStage decode(hart, cfg);

    Instruction in;
    in.inst = 0xFFFFFFFF;
    in.pc = 0x200;

    decode.rising_edge(in);
    CHECK(!hart.parked, "HART must not park until the falling edge");

    decode.falling_edge();
    CHECK(hart.parked, "illegal instruction must park the HART");
    CHECK(hart.parkReason == ParkReason::IllegalInstruction, "park reason must be IllegalInstruction");
    CHECK(decode.output().inst == 0x00000013, "illegal instruction must be replaced by a NOP bubble");
}

// ---------- Test 5: a later legal instruction after a legal one ----------
static void testBackToBack() {
    Config cfg;
    Hart hart(cfg, 0);
    DecodeStage decode(hart, cfg);

    Instruction a; a.inst = 0x00c58533; a.pc = 0x0;
    Instruction b; b.inst = 0x00a12023; b.pc = 0x4;

    decode.rising_edge(a); decode.falling_edge();
    decode.rising_edge(b); decode.falling_edge();
    CHECK(decode.output().inst == 0x00a12023, "second instruction must replace the first");
    CHECK(decode.output().pc == 0x4, "second pc must replace the first");
    CHECK(!hart.parked, "two legal instructions must not park the HART");
}

int main() {
    testKnownEncodings();
    testOpcodeSweep();
    testTwoPhaseLatch();
    testIllegalParks();
    testBackToBack();

    if (failures == 0) {
        cout << "All " << checks << " checks passed." << endl;
        return 0;
    }
    cout << failures << " of " << checks << " checks FAILED." << endl;
    return 1;
}