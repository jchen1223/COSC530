#include "execute.hpp"
#include "../pipeline/hazard.hpp"

// were gonna pass in the operation, left operand, and right operand 
// to the ALU function and it will return the result of the operation.
AluOutput alu(AluOp op, uint32_t left, uint32_t right) {
    AluOutput output;
    switch (op) {
        // this container or struct will hold our results alongside the flags

        // first three cases we have to care for signed vs unsigned
        // so we first check the 31st bit of the left and right operands to see if they are negative, 
        // and then we do the operation accordingly.
        case AluOp::Add: {
            // cast to a uint64_t to make sure the 33rd bit (result[32]) is preserved for the carry flag.
            // wide = (uint64)a + (uint64)b
            uint64_t wide = static_cast<uint64_t>(left) + static_cast<uint64_t>(right);
            output.result = static_cast<uint32_t>(wide);

            // check the results, just follow the formulas that Dr. Marz gives us in the write up.
            
            // for the negative flag, we just check the 31st bit of the result, which is the sign bit.
            // (r >> 31) & 1.
            if ((output.result >> 31) & 0x1) {
                output.flags.n = true;
            }

            // for the zero flag, we just check if the result is zero.
            // r == 0.
            if (output.result == 0) {
                output.flags.z = true;
            }

            // for the carry flag, we check the 33rd bit of the result, which is the carry bit.
            // (wide >> 32) & 1.
            if ((wide >> 32) & 0x1) {
                output.flags.c = true;
            }

            // for overflow
            // ((~(a ^ b) & (a ^ r)) >> 31) & 1
            if (((~(left ^ right) & (left ^ output.result)) >> 31) & 0x1) {
                output.flags.v = true;
            }

            return output;
        }

        case AluOp::Sub: {
            // wide = (uint64)a + (uint64)(~b) + 1 (equivalently (uint64)a + (uint64)(uint32)(-b))
            uint64_t wide = static_cast<uint64_t>(left) + static_cast<uint64_t>(~right) + 1;
            output.result = static_cast<uint32_t>(wide);

            // for the most part, follow the same logic as the Add case, but the overflow flag is different.
            // negative flag
            if ((output.result >> 31) & 0x1) {
                output.flags.n = true;
            }
            // zero flag
            if (output.result == 0) {
                output.flags.z = true;
            }
            // carry flag
            // should note that for Sub, a carry-out of 1 means no borrow, i.e., a >= b when both are treated as unsigned
            if ((wide >> 32) & 0x1) {
                output.flags.c = true;
            }
            // for overflow
            // (((a ^ b) & (a ^ r)) >> 31) & 1.
            if (((((left ^ right) & (left ^ output.result)) >> 31) & 0x1)) {
                output.flags.v = true;
            }
            return output;
        }
        
        // for the rest of the cases, we need to handle if there is signed overflow or divide by zero
        case AluOp::Mul: 
            output.result = left * right;
            return output;

        // signed, therefore i cast them to int32_t to make sure the division is signed.
        // as for operations that are similar where there is signed, we just cast to int32_t 
        // and for unsigned we just leave them as uint32_t.
        case AluOp::Div: {
            int32_t s_left = static_cast<int32_t>(left);
            int32_t s_right = static_cast<int32_t>(right);

            // handles if it is divide by zero
            if (s_right == 0) {
                // make -1 and return that
                output.result = 0xFFFFFFFFu; 

            // handles if it is INT_MIN / -1, which is an overflow case
            } else if (left == 0x80000000u && s_right == -1) {
                // INT_MIN overflow
                output.result = 0x80000000u;
            
            // do it normally and cast back to uint32_t to make sure the result is unsigned.
            } else {
                output.result = static_cast<uint32_t>(s_left / s_right);
            }
            return output;
        }

        case AluOp::DivU: {
            // handles if it is divide by zero
            if (right == 0) {
                // 2^32 - 1
                output.result = 0xFFFFFFFFu; 

            // normal case
            } else {
                output.result = left / right;
            }
            return output;
        }

        // Rem and RemU are similar to Div and DivU where they follow the same checks and logic but 
        // instead of returning the quotient, they return the remainder.
        case AluOp::Rem: {
            int32_t s_left = static_cast<int32_t>(left);
            int32_t s_right = static_cast<int32_t>(right);

            if (s_right == 0) {
                // here instead of returning 0xFFFFFFFFu, we return the left operand
                output.result = left;
            } else if (left == 0x80000000u && s_right == -1) {
                // here instead of returning 0x80000000u, we return 0
                output.result = 0u;
            } else {
                output.result = static_cast<uint32_t>(s_left % s_right);
            }
            return output;
        }

        case AluOp::RemU: {
            if (right == 0) {
                // here instead of returning 0xFFFFFFFFu, we return the left operand
                output.result = left;
            } else {
                output.result = left % right;
            }
            return output;
        }

        case AluOp::LeftShift:   
            // we do right AND 0x1F because the shift amount is only 5 bits, 
            // so we mask it to make sure we don't shift more than 31 bits.
            output.result = left << (right & 0x1F);
            return output;

        case AluOp::RightShiftA: 
            output.result = static_cast<uint32_t>(static_cast<int32_t>(left) >> (right & 0x1F));
            return output;

        case AluOp::RightShiftL: 
            output.result = left >> (right & 0x1F);
            return output;

        case AluOp::Or:          
            output.result = left | right;
            return output;

        case AluOp::Xor:         
            output.result = left ^ right;
            return output;

        case AluOp::And:         
            output.result = left & right;
            return output;

        default:                 
            return {0, {}};
    }
}

// to evaluate a branch, we need to check the funct3 field of the instruction and the flags from the ALU operation.
bool evaluateBranch(uint8_t funct3, const AluFlags& flags) {
    switch (funct3) {
        // BEQ
        case 0x0: 
            // z == 1
            return flags.z;

        // BNE
        case 0x1: 
            // z == 0
            return !flags.z;

        // BLT 
        case 0x4: 
            // n != v
            return flags.n != flags.v;

        // BGE
        case 0x5: 
            // n == v
            return flags.n == flags.v;

        // BLTU (borrow)
        case 0x6: 
            // c == 0
            return !flags.c;

        // BGEU (no borrow)
        case 0x7: 
            // c == 1
            return flags.c;

        default: 
            return false;
    }
}

// ExecuteStage is the stage of the pipeline that executes the instruction. 
// ExecuteStage constructor.
ExecuteStage::ExecuteStage(Hart& hart, BranchPredictor& predictor, const Instruction& memwb) : hart(hart), predictor(predictor), memwb(memwb) {
}

uint32_t ExecuteStage::forward(uint32_t reg, uint32_t regFileValue) {
    // because we want the latest thing in the register we check if the pipeline has the value
    // we first check the pipeline because it can be trapped in the pipeline 
    // and if isn't in the pipeline then its in the registers files

    // the register file value is our fallback safety net. If nothing in the pipeline matches,
    // we return it so the Execute stage knows it can safely use this original value as an input.

    // x0 is always 0, so we return the register file value
    if (reg == 0) {
        return regFileValue;
    }
    
    // find the nearest producer of the value in the pipeline.

    // EX/MEM
    if (current.rd == reg) {
        return current.result;  
    }
    // MEM/WB
    if (memwb.rd == reg) { 
        return memwb.result;
    }    
    return regFileValue;
}

void ExecuteStage::rising_edge(const Instruction& input) {
    next = input;
    redirectThisCycle = false;
    updatePending = false;

    // forwarding solves read after write hazards.
    // the idea of read after write is that the pipeline could have the updated value for a register 
    // but another stage needs the updated value of the register but since the value of the register is still
    // trapped in the pipeline, it will read the old value of the register instead of the updated value.
    // so forwarding solves this by pushing the updated value of the register to the stage that needs it, 
    // so it can use the updated value instead of the old value.

    // decode already told us (through ctrl, rs1 and rs2) which operands are real registers,
    // so execute never has to look at the instruction word itself.
    uint32_t left = input.left; 
    uint32_t right = input.right; 
    uint32_t disp = input.disp;
    // this instruction was held last tick: start from the operands that were already forwarded for it,
    // because the instruction that produced them has left the forwarding window by now.
    if (pinned) {
        left = pinLeft;
        right = pinRight;
        disp = pinDisp;
    }
    if (input.ctrl & CTRL_USES_RS1) {
        left = forward(input.rs1, left);
    }
    if (input.ctrl & CTRL_USES_RS2) {
        if (isStoreMemop(input.memop)) {
            // for a store, rs2 is the value being stored (strval/disp), not an ALU operand.
            disp = forward(input.rs2, disp);
        } else {
            right = forward(input.rs2, right);
        }
    }
    next.left = left; 
    next.right = right; 
    next.disp = disp;

    // call the alu function and give it the left and right operands, and the operation to perform so the aluop 
    // which are all in the input instruction. The ALU dispatches purely on aluop.
    // The result of the ALU operation is stored in the next instruction.
    AluOp aluop = static_cast<AluOp>(input.aluop);
    AluOutput results = alu(aluop, left, right);
    next.result = results.result;

    // the AluOp enum cannot be extended, so decode maps SLT/SLTU onto Sub and MULH/MULHSU/MULHU onto Mul.
    // funct3 (decoded once in the decode stage) tells those apart from plain SUB / MUL.
    uint8_t funct3 = input.funct3;
    
    // For SLT/SLTU, the ALU result is just the condition 
    // bit placed in bit 0 (result = (N != V) ? 1 : 0 and result = (C == 0) ? 1 : 0, respectively).
    // BRANCH also uses Sub, but its funct3 is never 2 or 3 (those encodings are illegal for branches).
    if (aluop == AluOp::Sub) {
        if (funct3 == 0x2) {
            // SLT signed comparison, so we check the N and V flags.
            next.result = (results.flags.n != results.flags.v) ? 1u : 0u;
        } else if (funct3 == 0x3) {
            // SLTU unsigned comparison, so we check the C flag (C == 0 means a borrow happened).
            next.result = (!results.flags.c) ? 1u : 0u;
        }
    } else if (aluop == AluOp::Mul) {
        // MUL, MULH, MULHSU, MULHU
        switch (funct3) {
            case 0x1: { 
                // MULH (Signed * Signed, Upper 32 bits)
                int64_t s1 = static_cast<int64_t>(static_cast<int32_t>(left));
                int64_t s2 = static_cast<int64_t>(static_cast<int32_t>(right));
                int64_t prod = s1 * s2;
                next.result = static_cast<uint32_t>(prod >> 32);
                break;
            }
            case 0x2: { 
                // MULHSU (Signed * Unsigned, Upper 32 bits)
                int64_t s1 = static_cast<int64_t>(static_cast<int32_t>(left));
                int64_t u2 = static_cast<int64_t>(static_cast<uint64_t>(right));
                int64_t prod = s1 * u2;
                next.result = static_cast<uint32_t>(prod >> 32);
                break;
            }
            case 0x3: { 
                // MULHU (Unsigned * Unsigned, Upper 32 bits)
                uint64_t u1 = static_cast<uint64_t>(left);
                uint64_t u2 = static_cast<uint64_t>(right);
                uint64_t prod = u1 * u2;
                next.result = static_cast<uint32_t>(prod >> 32);
                break;
            }
            default:
                // funct3 == 0x0 is standard MUL (lower 32 bits already in results.result)
                break;
        }
    }

    // now we have to handle branches and jumps and compare them against the fetch prediction.
    // decode tagged them in ctrl, so there is no opcode check here.
    bool isBranch = (input.ctrl & CTRL_BRANCH) != 0;
    bool isJal = (input.ctrl & CTRL_JAL) != 0;
    bool isJalr = (input.ctrl & CTRL_JALR) != 0;

    if (isBranch || isJal || isJalr) {
        // actual direction: conditional branches read the NZCV flags of the Sub the ALU just did,
        // JAL and JALR are unconditional so they are always taken.
        bool taken = isBranch ? evaluateBranch(funct3, results.flags) : true;

        // actual target PC. 
        // Branch and JAL are PC-relative. 
        // For JALR the ALU computed rs1 + imm (using the forwarded rs1) so we just clear bit 0.
        uint32_t target = isJalr ? (results.result & ~1u) : (input.pc + input.disp);
        uint32_t actualNext = taken ? target : (input.pc + 4);

        // JAL/JALR write the return address (PC + 4) into rd, so the ALU result is replaced with it.
        if (isJal || isJalr) {
            next.result = input.pc + 4;
        }

        // schedule the branch predictor update with the real outcome (applied on the falling edge so
        // that fetch, which reads the predictor on the rising edge, never sees it change mid-phase).
        // only conditional branches have an entry in the predictor. JAL/JALR are not predicted by it.
        if (isBranch) {
            updatePending = true;
            updatePC = input.pc;
            updateTaken = taken;
        }

        // misprediction check: compare where fetch actually went with where we should have gone.
        // this one comparison covers branches, JAL and JALR, so none of them bypass it.
        // A correct prediction leaves redirectThisCycle false, so it costs no bubble.
        if (actualNext != input.predictedPC) {
            redirectThisCycle = true;
            redirectPC = actualNext;
        }
    }
}

void ExecuteStage::falling_edge(bool hold, bool squash) {
    // squash: an older instruction faulted in the memory stage, so whatever is executing is younger than
    // the fault and must vanish without side effects (no latch, no predictor update).
    if (squash) {
        pinned = false;
        updatePending = false;
        current = Instruction{};
        return;
    }
    // structural stall: this instruction is not consumed, it will be re-executed once the stall ends,
    // so neither the EX/MEM latch nor the branch predictor may change now (no double update).
    if (hold) {
        updatePending = false;
        pinned = true;
        pinLeft = next.left;
        pinRight = next.right;
        pinDisp = next.disp;
        return;
    }
    // the instruction is consumed now, so the next one starts from its own decoded operands
    pinned = false;
    if (updatePending) {
        predictor.update(updatePC, updateTaken);
        // Reset for next cycle
        updatePending = false; 
    }
    current = next;
}

const Instruction& ExecuteStage::output() const {
    return current;
}