#ifndef EXECUTE_HPP
#define EXECUTE_HPP

#include <cstdint>
#include "../pipeline/pipeline.hpp"
#include "../registers/registers.hpp"
#include "../branchpredictor/branchpredictor.hpp"

struct AluFlags { 
    // n = negative, z = zero, c = carry, v = overflow
    // these flags are for if the result calculation is negative, zero, carry, or overflow.

    bool n = false; 
    bool z = false; 
    bool c = false; 
    bool v = false; 
};

struct AluOutput { 
    uint32_t result = 0; 
    AluFlags flags; 
};

AluOutput alu(AluOp op, uint32_t left, uint32_t right);
bool evaluateBranch(uint8_t funct3, const AluFlags& flags);

class ExecuteStage {
    private:
        Hart& hart;
        Instruction current;
        Instruction next;
        BranchPredictor& predictor;
        // MEM/WB latch. Read-only: execute forwards from it but never writes it.
        const Instruction& memwb;
        
        // Branch predictor update state. Captured on the rising edge, applied on the falling edge.
        bool updatePending = false;
        uint32_t updatePC = 0;
        bool updateTaken = false;

        // Operands that were already forwarded for the instruction currently being held. While the memory
        // stage stalls, the producer that was in the forwarding window moves on, so these keep the value alive.
        bool pinned = false;
        uint32_t pinLeft = 0;
        uint32_t pinRight = 0;
        uint32_t pinDisp = 0;

        // Redirect state
        bool redirectThisCycle = false;
        uint32_t redirectPC = 0;

        uint32_t forward(uint32_t reg, uint32_t regFileValue);

    public:
        ExecuteStage(Hart& hart, BranchPredictor& predictor, const Instruction& memwb);

        void rising_edge(const Instruction& input);
        // hold: freeze the EX/MEM latch while the memory stage is stalled (see MemStage).
        void falling_edge(bool hold = false, bool squash = false);
        const Instruction& output() const;

        // True when the branch/jump now in execute was mispredicted. The driver reads this between the
        // rising and falling edge and uses it to squash IF and ID and to redirect the PC.
        bool redirecting() const { return redirectThisCycle; }

        // The corrected PC to fetch from next (only meaningful while redirecting() is true).
        uint32_t redirectTarget() const { return redirectPC; }

};

#endif