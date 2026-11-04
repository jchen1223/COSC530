#include "fetch.hpp"
#include "../pipeline/pipeline.hpp"
#include "../sign_extend.hpp"

// constructor for the fetch stage
// it'll just need the reference to the hart, memory, and the hart's pc. 
// The hart's pc will be used to fetch the first instruction.
FetchStage::FetchStage(Hart& h, Memory& m, BranchPredictor& bp)
    : hart(h), memory(m), predictor(bp), nextPC(h.pc),
      fetchedRealInstruction(false), faultThisCycle(false), faultReason(ParkReason::None) {}

/* TODO: Do this in a later checkpoint */
// Stub for SV32 translation (the MMU/TLB comes in a later part).
bool FetchStage::translate(uint32_t, uint32_t&) const {
    return false;
}

bool FetchStage::fetchWord(uint32_t vaddr, uint32_t& word, ParkReason& reason) {
    uint32_t paddr = vaddr;

    // SATP.MODE is bit 31. If set, the address is virtual and must be translated.
    if ((hart.getCSRregister(0x180) >> 31) != 0) {
        if (!translate(vaddr, paddr)) {
            reason = ParkReason::InstrPageFault;
            return false;
        }
    }

    // check if the address is within the bounds of the memory
    if (paddr > memory.size() || memory.size() - paddr < 4) {
        reason = ParkReason::InstrAccessFault;
        return false;
    }

    // so to construct a little-endianword, we need to read 4 bytes from memory starting with the least significant byte would 
    // be at the lowest memory address.
    
    // little eidan so we have to read the least significant byte first and then shift the next byte by 8 bits, 
    // the next by 16 bits, and the last by 24 bits.
    word = static_cast<uint32_t>(memory.readByte(paddr))
         | (static_cast<uint32_t>(memory.readByte(paddr + 1)) << 8)
         | (static_cast<uint32_t>(memory.readByte(paddr + 2)) << 16)
         | (static_cast<uint32_t>(memory.readByte(paddr + 3)) << 24);
    return true;
}

/* TODO: Find whether the instruction is a branch or jump. For now it returns false so it can always have the
pc + 4 bytes behavior */
bool FetchStage::isBranchOrJump(uint32_t) const {
    return false;
}

/* TODO: compute the signed branch/jump offset from the instruction's immediate fields. Placeholder returns 0. 
This way we have the pc + 4 byte behavior for now. */
uint32_t FetchStage::branchOffset(uint32_t) const {
    return 0;
}

// rising edge and falling edge are apart of the clock cycle. each edge represents what action the pipeline is allowed to do
// so on a rising edge, the stage (e.g. fetch stage) is allowed to read from the previous stage and compute the next state of the pipeline.
// on a falling edge, the stage is allowed to write to the next stage and update its own state.

// rising edge writes the next instruction to the current instruction and computes the next PC
void FetchStage::rising_edge() {
    /*
    On a rising edge, we assume everything is nothing and we will try to fetch the instruction at the current PC. 
    If we can fetch it, then we will set the next instruction to be that instruction and compute the next PC to be the 
    current PC + 4. If we can't fetch it, then we will set the next instruction to be a NOP and park the hart.
    */

    // default is a NOP bubble
    next = Instruction{};
    // a little confusing but reminder that nextPC is the current PC at this stage and not necessarily the next PC. 
    // the next PC is computed after the instruction is fetched.
    // grab the current PC from the hart and try to fetch the instruction at that address   
    nextPC = hart.pc;

    fetchedRealInstruction = false;
    faultThisCycle = false;
    faultReason = ParkReason::None;

    // If the hart is parked, we don't fetch any instruction and just emit a NOP. 
    if (hart.parked) {
        return;                      
    }

    // These are the variables that will hold the fetched instruction and the reason for a fault if it occurs.
    uint32_t word = 0;
    ParkReason reason = ParkReason::None;
    
    // First we check if we can't fetch the instruction at the current PC. 
    // If we can't, then we set the faultThisCycle to true (this later parks the hart in falling edge)
    // and record the reason for the fault.
    if (!fetchWord(hart.pc, word, reason)) {
        // park on the falling edge
        faultThisCycle = true;             
        faultReason = reason;
        return;
    }

    // if we can fetch the instruction, then we can set the next instruction to be that instruction 
    // and compute the next PC to be the current PC + 4
    // fetch only fills inst field of the instruction struct. the rest of the fields will be filled in by the decode stage.
    next.inst = word;
    // store the current PC in the instruction for later use (e.g., AUIPC)                
    next.pc = hart.pc;  
    fetchedRealInstruction = true;
    nextPC = hart.pc + 4;           
    
    // The PC does not always advance by 4 since a taken branch or a jump redirects it.
    /* TODO: decode the instruction to detect branches/jumps, consult the
    predictor, and redirect the PC. The helpers below are placeholders for now. */
    if (isBranchOrJump(word)) {
        bool taken = predictor.predict(hart.pc);
        if (taken) {
            nextPC = hart.pc + branchOffset(word);
        }
    }

    return;
}

// if a stage takes too long to read data or basically has unfinished business in the rising edge,
// then it will publish a nop instruction to the next stage and not update the PC. 

// falling edge 
void FetchStage::falling_edge() {
    // set the current instruction to the next instruction
    current = next;
    // update the hart's PC to the next PC
    hart.pc = nextPC;

    // if a real instruction was fetched, then increment the instret CSR register.
    if (fetchedRealInstruction) {
        hart.incrementInstret();     
    }

    // if the fetch stage faulted, then park the hart and record the reason.
    if (faultThisCycle) {
        hart.park(faultReason);
    }
}

const Instruction& FetchStage::output() const {
    return current;
}