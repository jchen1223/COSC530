/*
* Unit tests for Category C: field extraction and immediate reconstruction, through extract().
* Build and run (from /project):
*   g++ -std=c++23 -Wall -Wextra tests/test_decode_c.cpp decode/decode.cpp registers/registers.cpp -o test_decode_c
*   ./test_decode_c
*/

#include <cstdint>
#include <iostream>
#include "../decode/decode.hpp"

using namespace std;

static int checks = 0;
static int failures = 0;

#define CHECK_EQ(got, want, label) \
    do { checks++; if ((got) != (want)) { failures++; \
        cout << "FAIL: " << label << ": expected 0x" << hex << (uint32_t)(want) \
             << ", got 0x" << (uint32_t)(got) << dec << endl; } } while (0)

static void testFields() {
    // add a0, a1, a2
    Fields add = extract(0x00c58533, InstType::R);
    CHECK_EQ(add.rd, 10u, "add rd");
    CHECK_EQ(add.rs1, 11u, "add rs1");
    CHECK_EQ(add.rs2, 12u, "add rs2");
    CHECK_EQ(add.funct3, 0u, "add funct3");
    CHECK_EQ(add.funct7, 0x00u, "add funct7");
    CHECK_EQ(add.imm, 0u, "R-type has no immediate");
    // sub (funct7 = 0x20) and mul (funct7 = 0x01)
    CHECK_EQ(extract(0x40c58533, InstType::R).funct7, 0x20u, "sub funct7");
    CHECK_EQ(extract(0x02c58533, InstType::R).funct7, 0x01u, "mul funct7");
    // highest registers
    CHECK_EQ(extract(0x00000F80 | 0x33, InstType::R).rd, 31u, "rd = x31");
    CHECK_EQ(extract(0x000F8000 | 0x33, InstType::R).rs1, 31u, "rs1 = x31");
    CHECK_EQ(extract(0x01F00000 | 0x33, InstType::R).rs2, 31u, "rs2 = x31");
}

static void testShamt() {
    // slli x1, x2, 5
    CHECK_EQ(extract(0x00511093, InstType::I).shamt, 5u, "slli shamt");
    // srai x1, x2, 31: imm field is 0x41F, but shamt must be 31 (masked to 5 bits)
    Fields srai = extract(0x41F15093, InstType::I);
    CHECK_EQ(srai.shamt, 31u, "srai shamt masked");
    CHECK_EQ(srai.funct7, 0x20u, "srai funct7");
    CHECK_EQ(srai.funct3, 5u, "srai funct3");
}

static void testImmI() {
    CHECK_EQ(extract(0x06430293, InstType::I).imm, 100u,        "addi x5,x6,100");
    CHECK_EQ(extract(0x7FF00093, InstType::I).imm, 0x7FFu,      "addi imm = +2047");
    CHECK_EQ(extract(0xFFF10093, InstType::I).imm, 0xFFFFFFFFu, "addi x1,x2,-1");
    CHECK_EQ(extract(0x80000093, InstType::I).imm, 0xFFFFF800u, "addi imm = -2048");
    CHECK_EQ(extract(0x00000013, InstType::I).imm, 0u,          "nop imm");
}

static void testImmS() {
    CHECK_EQ(extract(0x00B12423, InstType::S).imm, 8u,          "sw a1,8(sp)");
    CHECK_EQ(extract(0xFEB12E23, InstType::S).imm, 0xFFFFFFFCu, "sw a1,-4(sp)");
    CHECK_EQ(extract(0x7E002FA3, InstType::S).imm, 0x7FFu,      "sw imm = +2047");
    CHECK_EQ(extract(0x80002023, InstType::S).imm, 0xFFFFF800u, "sw imm = -2048");
    // inst[11:7] is part of the immediate, so rd must be 0 for S
    CHECK_EQ(extract(0x00B12423, InstType::S).rd, 0u,           "S-type rd is 0");
}

static void testImmB() {
    CHECK_EQ(extract(0x00B50463, InstType::B).imm, 8u,          "beq a0,a1,+8");
    CHECK_EQ(extract(0xFE000EE3, InstType::B).imm, 0xFFFFFFFCu, "beq x0,x0,-4");
    CHECK_EQ(extract(0x000000E3, InstType::B).imm, 0x800u,      "beq imm bit 11 (inst[7])");
    CHECK_EQ(extract(0x7E000FE3, InstType::B).imm, 0xFFEu,      "beq imm = +4094");
    CHECK_EQ(extract(0x80000063, InstType::B).imm, 0xFFFFF000u, "beq imm = -4096");
    CHECK_EQ(extract(0x00B50463, InstType::B).rd, 0u,           "B-type rd is 0");
}

static void testImmU() {
    Fields lui = extract(0x000012B7, InstType::U);
    CHECK_EQ(lui.imm, 0x00001000u, "lui t0,1");
    CHECK_EQ(lui.rd, 5u,           "lui rd = t0");
    CHECK_EQ(extract(0x000FE117, InstType::U).imm, 0x000FE000u, "auipc sp,0xfe");
    CHECK_EQ(extract(0xFFFFF0B7, InstType::U).imm, 0xFFFFF000u, "lui x1,0xFFFFF");
}

static void testImmJ() {
    CHECK_EQ(extract(0x0040006F, InstType::J).imm, 4u,          "jal x0,+4");
    CHECK_EQ(extract(0xFFDFF06F, InstType::J).imm, 0xFFFFFFFCu, "jal x0,-4");
    CHECK_EQ(extract(0x0010006F, InstType::J).imm, 0x800u,      "jal imm bit 11 (inst[20])");
    CHECK_EQ(extract(0x0000106F, InstType::J).imm, 0x1000u,     "jal imm bit 12 (inst[12])");
    CHECK_EQ(extract(0x0008006F, InstType::J).imm, 0x80000u,    "jal imm bit 19 (inst[19])");
    CHECK_EQ(extract(0x8000006F, InstType::J).imm, 0xFFF00000u, "jal imm = -1048576");
    // jal ra, +4
    CHECK_EQ(extract(0x004000EF, InstType::J).rd, 1u,           "jal rd = ra");
}

static void testIllegal() {
    Fields f = extract(0xFFFFFFFF, InstType::Illegal);
    CHECK_EQ(f.rd, 0u, "illegal rd");
    CHECK_EQ(f.imm, 0u, "illegal imm");
}

int main() {
    testFields();
    testShamt();
    testImmI();
    testImmS();
    testImmB();
    testImmU();
    testImmJ();
    testIllegal();

    if (failures == 0) {
        cout << "All " << checks << " checks passed." << endl;
        return 0;
    }
    cout << failures << " of " << checks << " checks FAILED." << endl;
    return 1;
}