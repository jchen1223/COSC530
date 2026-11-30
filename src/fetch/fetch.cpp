#include "fetch.hpp"
#include "../pipeline/pipeline.hpp"
#include "../decode/decode.hpp"
#include "../sign_extend.hpp"

// constructor for the fetch stage
// it'll just need the reference to the hart, memory, and the hart's pc. 
// The hart's pc will be used to fetch the first instruction.
FetchStage::FetchStage(Hart& h, Memory& m, BranchPredictor& bp, Mmu& mmuRef)
    : hart(h), memory(m), predictor(bp), mmu(mmuRef), nextPC(h.pc),
      fetchedRealInstruction(false), faultThisCycle(false), faultReason(ParkReason::None) {}

bool FetchStage::fetchWord(uint32_t vaddr, uint32_t& word, ParkReason& reason) {
    uint32_t paddr = vaddr;

    // The MMU checks SATP.MODE itself (BARE / -mmu off => paddr == vaddr) and walks SV32 otherwise.
    // Fetch does not stall for the walk cost (it has no stall input), so the cycles are ignored.
    uint32_t walkCycles = 0;
    MmuStatus status = mmu.translate(vaddr, AccessType::Fetch, paddr, walkCycles);
    if (status != MmuStatus::Ok) {
        reason = (status == MmuStatus::AccessFault) ? ParkReason::InstrAccessFault : ParkReason::InstrPageFault;
        return false;
    }

    // check if the address is within the bounds of the memory
    if (!memory.inBounds(paddr, 4)) {
        reason = ParkReason::InstrAccessFault;
        return false;
    }

    // so to construct a little-endianword, we need to read 4 bytes from memory starting with the least significant byte would 
    // be at the lowest memory address.
    
    // little eidan so we have to read the least significant byte first and then shift the next byte by 8 bits, 
    // the next by 16 bits, and the last by 24 bits.
    // readLE takes the RAM lock, so a fetch can never see a half-written word from another HART.
    word = memory.readLE(paddr, 4);
    return true;
}

// Find whether the instruction is a branch or jump. 
bool FetchStage::isBranchOrJump(uint32_t word) const {
    uint32_t opcode = word & 0x7Fu;

    // Returns true for JAL or BRANCH
    return (opcode == 0x6F || opcode == 0x63); 
}

// compute the signed branch/jump offset from the instruction's immediate fields. 
uint32_t FetchStage::branchOffset(uint32_t word) const {
    uint32_t opcode = word & 0x7Fu;
    if (opcode == 0x6F) {
        return extract(word, InstType::J).imm;
    } else if (opcode == 0x63) {
        return extract(word, InstType::B).imm;
    }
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

    // if the instruction is a branch or jump, we need to consult the branch predictor to see if we should redirect the PC.
    // default to nextPC if not taken
    uint32_t predictedTarget = hart.pc + 4;  

    if (isBranchOrJump(word)) {
        // JAL never asks the predictor
        bool isJal = ((word & 0x7Fu) == 0x6F);
        bool taken = isJal ? true : predictor.predict(hart.pc);  
        if (taken) {
            predictedTarget = hart.pc + branchOffset(word);
        } 
    }
    next.predictedPC = predictedTarget;   // next.pc stays the instruction's own address
    nextPC = predictedTarget;

    return;
}

// if a stage takes too long to read data or basically has unfinished business in the rising edge,
// then it will publish a nop instruction to the next stage and not update the PC. 

// falling edge 
void FetchStage::falling_edge(bool stallThisCycle, bool redirectThisCycle, uint32_t redirectPC, bool serializing) {
    if (redirectThisCycle && serializing) {
        // drop whatever was fetched this cycle because it is younger than an ECALL and refetch it later.

        // nothing is counted toward instret and fetch faults from the dropped fetch are ignored, because the
        // same address will be fetched again once the ECALL has retired. but the HART's own cycle still counts.
        current = Instruction{};
        hart.pc = redirectPC;
        if (!hart.parked) {
            hart.incrementTickCycle();
        }
        return;
    }

    if (redirectThisCycle) {
        // the instruction fetched this cycle is on the wrong path, but it was still fetched, so it still
        // counts toward instret ("flushed instructions still count").
        if (fetchedRealInstruction) {
            hart.incrementInstret();
        }

        // a fetch fault can only have come from the wrong path if a branch/jump was still in flight when
        // the redirect arrives (an earlier fault would have stopped the branch from being fetched at all).
        // undo that park so the corrected path can run. Illegal-instruction parks are untouched.
        if (hart.parked && (hart.parkReason == ParkReason::InstrAccessFault ||
                            hart.parkReason == ParkReason::InstrPageFault)) {
            hart.parked = false;
            hart.parkReason = ParkReason::None;
        }

        // emit a bubble so nothing downstream acts on garbage
        current = Instruction{};  
        // if the branch predictor mispredicted, we need to redirect the PC to the correct target.
        hart.pc = redirectPC;
        // the PC moved, so this was a real cycle for the HART.
        hart.incrementTickCycle();
        return;
    }

    if (stallThisCycle) {
        // if the pipeline is stalled, we don't update the current instruction or the PC.
        return;
    }

    // Zicntr: the cycle counter only counts cycles where the PC is not frozen. A stalled cycle returned
    // above, and a parked HART (PC frozen, fetching NOPs) must not count either.
    if (!hart.parked) {
        hart.incrementTickCycle();
    }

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