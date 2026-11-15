#ifndef PIPELINE_HPP
#define PIPELINE_HPP

#include <cstdint>

constexpr uint8_t CTRL_USES_RS1 = 1u << 0;  // rs1 is a real register operand
constexpr uint8_t CTRL_USES_RS2 = 1u << 1;  // rs2 is a real register operand
constexpr uint8_t CTRL_BRANCH = 1u << 2;    // conditional branch
constexpr uint8_t CTRL_JAL = 1u << 3;
constexpr uint8_t CTRL_JALR = 1u << 4;
constexpr uint8_t CTRL_AMO = 1u << 5;       // load from memory

enum class AluOp {
    Add,         // Signed addition
    Sub,         // Signed subtraction (or comparison for BRANCH)
    Mul,         // Signed multiplication
    Div,         // Signed division
    DivU,        // Unsigned division
    Rem,         // Signed remainder
    RemU,        // Unsigned remainder (modulo)
    LeftShift,   // Logical left shift
    RightShiftA, // Arithmetic right shift
    RightShiftL, // Logical right shift
    Or,          // Bitwise inclusive OR
    Xor,         // Bitwise exclusive OR
    And,         // Bitwise AND
};

// just follow the struct of the instruction in the ISA write up. 
// this is the data that is passed between stages of the pipeline.
struct Instruction {
    // defaults to NOP (addi x0, x0, 0)
    uint32_t inst = 0x00000013;
    uint32_t left = 0;
    uint32_t right = 0;
    uint32_t result = 0;
    uint32_t disp = 0;
    uint8_t rd = 0;
    uint8_t memop = 0;
    uint8_t aluop = 0;

    // program counter for some instructions (e.g., AUIPC)
    uint32_t pc = 0;

    // inside struct Instruction:
    uint32_t predictedPC = 0;   // where fetch sent the PC after this instruction
    uint8_t ctrl = 0;          // flags set by decode for execute (CTRL_*)

    // Fields decoded once in the decode stage so that execute never has to look at the raw
    // instruction word. Execute needs the source register numbers to forward operands, and funct3
    // to pick between instructions that share one AluOp (SLT/SLTU/SUB, MUL/MULH*, the six branches).
    uint8_t rs1 = 0;           // source register 1 index
    uint8_t rs2 = 0;           // source register 2 index
    uint8_t funct3 = 0;        // inst[14:12]
};

#endif