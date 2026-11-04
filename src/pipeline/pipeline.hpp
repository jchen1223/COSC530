#ifndef PIPELINE_HPP
#define PIPELINE_HPP

#include <cstdint>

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
};

#endif