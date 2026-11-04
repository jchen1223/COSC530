#ifndef DECODE_HPP
#define DECODE_HPP

#include <cstdint>
#include "../pipeline/pipeline.hpp"
#include "../registers/registers.hpp"
#include "../config/config.hpp"

// The six RISC-V instruction formats, plus Illegal for anything we don't support.
enum class InstType : uint8_t { 
    R, 
    I, 
    S, 
    B, 
    U, 
    J, 
    Illegal 
};

// I added this as a function so that I can test the classify function in 
// isolation, without needing to create a DecodeStage object.
InstType classify(uint32_t inst);

// Instruction Type Fields, extracted from the instruction based on its type.
struct Fields {
    uint32_t rd = 0, rs1 = 0, rs2 = 0;
    uint32_t funct3 = 0, funct7 = 0;
    uint32_t shamt = 0;   // I-type only: inst[24:20], for SLLI/SRLI/SRAI
    uint32_t imm = 0;     // sign-extended immediate for this type (0 for R-type)
};

Fields extract(uint32_t inst, InstType type);

class DecodeStage {
    private:
        Hart& hart;
        bool mEnabled;  // risc32m enables multiplication and division instructions, which are not part of the base risc32i instruction set
        bool aEnabled;  // risc32a enables atomic instructions, which are not part of the base risc32i instruction set
        Instruction current;
        Instruction next;

        // set on the rising edge, parks the HART on the falling edge
        bool illegalThisCycle = false;  

    public:
        DecodeStage(Hart& hart, const Config& config);

        void rising_edge(const Instruction& input);
        void falling_edge();
        const Instruction& output() const;
};


#endif