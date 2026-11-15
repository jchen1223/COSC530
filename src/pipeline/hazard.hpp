#ifndef HAZARD_HPP
#define HAZARD_HPP
#include <cstdint>

// gets the register numbers for rs1 and rs2 from the instruction.
inline uint32_t getrs1RegisterFromOffset(uint32_t inst) { 
    return (inst >> 15) & 0x1Fu; 
}

inline uint32_t getrs2RegisterFromOffset(uint32_t inst) { 
    return (inst >> 20) & 0x1Fu; 
}

// checks if the instruction uses rs1 or rs2. 
// the usesRs1 and usesRs2 functions ensure we only forward data when an instruction genuinely reads that register as an operand. 
// this prevents accidental forwarding into other instructions like LUI, which use those register slots for immediate data instead.
inline bool usesRs1(uint32_t inst) {
    switch (inst & 0x7F) {
        case 0x33: 
        case 0x13: 
        case 0x03: 
        case 0x67: 
        case 0x23: 
        case 0x63: 
        case 0x2F:
            return true;

        // sfence.vma, csrrw/s/c
        case 0x73: { 
            uint32_t f3 = (inst >> 12) & 0x7u;
            return f3 == 0 ? ((inst >> 25) == 0x09) : (f3 < 4); 
        }  

        default: 
            return false;
    }
}

inline bool usesRs2(uint32_t inst) {
    switch (inst & 0x7F) {
        case 0x33: 
        case 0x23: 
        case 0x63: 
            return true;
        case 0x2F: 
            // all AMOs except lr.w
            return (inst >> 27) != 0x02;                      
        case 0x73: 
            return ((inst >> 12) & 0x7u) == 0 && (inst >> 25) == 0x09;
        default: 
            return false;
    }
}

// uses memop to verify if an instruction is a memory load rather than a store or a non-memory operation.
inline bool isLoadMemop(uint8_t memop) { 
    // load memops are 0b001 (byte), 0b010 (half), 0b011 (word)
    // store memops are 0b101 (byte), 0b110 (half), 0b111 (word)
    // so bit 2 separates loads from stores and 0 means no memory operation.
    return memop != 0 && (memop & 0b100) == 0; 
}

// true when memop says this instruction is a store (bit 2 set). Execute uses this instead of looking
// at the opcode to know that rs2 is the value to store (strval/disp) and not an ALU operand.
inline bool isStoreMemop(uint8_t memop) {
    return (memop & 0b100) != 0;
}

#endif