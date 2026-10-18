#ifndef PIPELINE_HPP
#define PIPELINE_HPP

#include <cstdint>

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
};

#endif