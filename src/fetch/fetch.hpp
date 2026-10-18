#ifndef FETCH_HPP
#define FETCH_HPP

#include <cstdint>
#include "../memory/memory.hpp"
#include "../registers/registers.hpp"
#include "../pipeline/pipeline.hpp"
#include "../branchpredictor/branchpredictor.hpp"

class FetchStage {
    private:

        // need to know which hart is at the fetch stage and also need to know 
        // which memory is being used to fetch the instruction from.
        Hart& hart;
        Memory& memory;
        // every hart needs their own predictor so we need to pass in the reference to the branch predictor for this hart.
        BranchPredictor& predictor;

        Instruction current;   // latched output that Decode reads
        Instruction next;      // written on the rising edge
        uint32_t nextPC;       // PC computed on the rising edge

        // true if a real instruction was fetched (for instret)
        bool fetchedRealInstruction; 
        // true if this cycle's fetch faulted
        bool faultThisCycle;            
        // why it faulted
        ParkReason faultReason;    

        /* TODO: Do this in the future. */
        // SV32 translation. Not fully implemented so it fails, but fetch with SATP.MODE=1 parks the HART.
        bool translate(uint32_t vaddr, uint32_t& paddr) const;

        // Reads 4 bytes at addr as a little-endian word. Returns false if out of RAM.
        bool fetchWord(uint32_t addr, uint32_t& word, ParkReason& reason);

        /* TODO : real decode. For now this is a placeholder that always returns false, so fetch always advances the PC by 4. */
        bool isBranchOrJump(uint32_t inst) const;

        /* TODO: compute the signed branch/jump offset from the instruction's immediate fields. Placeholder returns 0. */
        uint32_t branchOffset(uint32_t inst) const;

    public:
        FetchStage(Hart& h, Memory& m, BranchPredictor& bp);
        void rising_edge();
        void falling_edge();
        const Instruction& output() const;
};
#endif