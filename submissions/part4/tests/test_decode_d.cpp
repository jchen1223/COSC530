/*
* Unit tests for Category D: operand selection and rising-edge register reads.
* Build and run (from /project):
*   g++ -std=c++23 -Wall -Wextra tests/test_decode_d.cpp decode/decode.cpp registers/registers.cpp -o test_decode_d
*   ./test_decode_d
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

// Run one instruction through a full rising + falling edge and return decode's output.
static Instruction run(Hart& hart, const Config& cfg, uint32_t word, uint32_t pc = 0) {
    DecodeStage decode(hart, cfg);
    Instruction in;
    in.inst = word;
    in.pc = pc;
    decode.rising_edge(in);
    decode.falling_edge();
    return decode.output();
}

int main() {
    Config cfg;
    Hart hart(cfg, 0);
    hart.registers.write(2, 0x1000);    // sp
    hart.registers.write(6, 50);
    hart.registers.write(1, 0x2468);    // ra
    hart.registers.write(10, 0x77);
    hart.registers.write(11, 7);
    hart.registers.write(12, 9);

    // R-type: add a0, a1, a2
    Instruction r = run(hart, cfg, 0x00c58533);
    CHECK_EQ(r.left, 7, "add left = x11");
    CHECK_EQ(r.right, 9, "add right = x12");
    CHECK_EQ(r.rd, 10, "add rd");

    // I-type: addi x5, x6, 100  (right comes from the immediate, not a register)
    Instruction i = run(hart, cfg, 0x06430293);
    CHECK_EQ(i.left, 50, "addi left = x6");
    CHECK_EQ(i.right, 100, "addi right = imm");
    CHECK_EQ(i.rd, 5, "addi rd");

    // I-type negative immediate: addi x1, x2, -1
    Instruction neg = run(hart, cfg, 0xFFF10093);
    CHECK_EQ(neg.right, 0xFFFFFFFFu, "addi -1 right");

    // Shift immediate: srai x1, x2, 31 (right must be 31, not 0x41F)
    Instruction srai = run(hart, cfg, 0x41F15093);
    CHECK_EQ(srai.left, 0x1000, "srai left = x2");
    CHECK_EQ(srai.right, 31, "srai right = shamt");

    // JALR: ret = jalr x0, 0(ra). I-type, left = ra, right = 0, not PC-relative
    Instruction jalr = run(hart, cfg, 0x00008067, 0x500);
    CHECK_EQ(jalr.left, 0x2468, "jalr left = ra");
    CHECK_EQ(jalr.right, 0, "jalr right = imm");
    CHECK_EQ(jalr.rd, 0, "jalr rd = x0");

    // S-type: sw a1, 8(sp). base in left, offset in right, store data in disp, rd = 0
    Instruction s = run(hart, cfg, 0x00B12423);
    CHECK_EQ(s.left, 0x1000, "sw left = sp");
    CHECK_EQ(s.right, 8, "sw right = offset");
    CHECK_EQ(s.disp, 7, "sw disp = x11 (store value)");
    CHECK_EQ(s.rd, 0, "sw rd = 0");

    // B-type: beq a0, a1, +8. left/right = rs1/rs2, disp = offset, rd = 0
    Instruction b = run(hart, cfg, 0x00B50463);
    CHECK_EQ(b.left, 0x77, "beq left = x10");
    CHECK_EQ(b.right, 7, "beq right = x11");
    CHECK_EQ(b.disp, 8, "beq disp = offset");
    CHECK_EQ(b.rd, 0, "beq rd = 0");

    // LUI t0, 1: left = 0, right = 0x1000
    Instruction lui = run(hart, cfg, 0x000012B7, 0x3000);
    CHECK_EQ(lui.left, 0, "lui left = 0");
    CHECK_EQ(lui.right, 0x1000, "lui right = imm");
    CHECK_EQ(lui.rd, 5, "lui rd");

    // AUIPC sp, 0xfe at pc 0x2000: left = the instruction's own pc
    Instruction auipc = run(hart, cfg, 0x000FE117, 0x2000);
    CHECK_EQ(auipc.left, 0x2000, "auipc left = its own pc");
    CHECK_EQ(auipc.right, 0xFE000, "auipc right = imm");
    CHECK_EQ(auipc.rd, 2, "auipc rd");

    // JAL ra, +4: disp = offset, rd = ra
    Instruction jal = run(hart, cfg, 0x004000EF, 0x100);
    CHECK_EQ(jal.disp, 4, "jal disp = offset");
    CHECK_EQ(jal.rd, 1, "jal rd = ra");

    // CSR: csrr a0, cycle (csrrs a0, 0xC00, x0). The CSR number must NOT be sign-extended
    Instruction csr = run(hart, cfg, 0xC0002573);
    CHECK_EQ(csr.right, 0xC00, "csrrs right = csr number");
    CHECK_EQ(csr.rd, 10, "csrrs rd");

    // CSR immediate form: csrrwi a0, 0xC00, 31. left = zimm (31), not register x31
    hart.registers.write(31, 0xDEAD);
    Instruction csri = run(hart, cfg, 0xC00FD573);
    CHECK_EQ(csri.left, 31, "csrrwi left = zimm, not a register read");
    CHECK_EQ(csri.right, 0xC00, "csrrwi right = csr number");

    // Timing: registers are read on the RISING edge, so a change between edges must not show up
    {
        Hart h2(cfg, 0);
        h2.registers.write(11, 7);
        h2.registers.write(12, 9);
        DecodeStage decode(h2, cfg);
        Instruction in;
        in.inst = 0x00c58533;   // add a0, a1, a2
        decode.rising_edge(in);
        h2.registers.write(11, 1000);   // write lands between the edges
        decode.falling_edge();
        CHECK_EQ(decode.output().left, 7, "left must hold the value read on the rising edge");
    }

    if (failures == 0) {
        cout << "All " << checks << " checks passed." << endl;
        return 0;
    }
    cout << failures << " of " << checks << " checks FAILED." << endl;
    return 1;
}