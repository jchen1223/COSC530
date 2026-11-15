#include "decode.hpp"
#include "../pipeline/hazard.hpp"
#include "../sign_extend.hpp"

DecodeStage::DecodeStage(Hart& h, const Config& config)
    : hart(h), mEnabled(config.m), aEnabled(config.a) {}

// Classify an instruction by its 7-bit opcode, so inst[6:0]. 
// Each opcode maps to exactly one type.
InstType classify(uint32_t inst) {
    // So if I need the first 7 bits, then it would be 0111 1111, which is 0x7F in hex.
    // Then we use the AND operator to mask out the other bits, leaving only the first 7 bits and 
    // preserving the original value of those bits.
    switch (inst & 0x7F) {
        case 0x33:  // OP
        case 0x2F:  // AMO (R-like: funct5/aq/rl sit where funct7 would be)
            return InstType::R;
        case 0x03:  // LOAD
        case 0x13:  // OP-IMM
        case 0x67:  // JALR (I-type, not J)
        case 0x73:  // SYSTEM (CSR ops, ECALL, SFENCE.VMA)
            return InstType::I;
        case 0x23:  // STORE
            return InstType::S;
        case 0x63:  // BRANCH
            return InstType::B;
        case 0x17:  // AUIPC
        case 0x37:  // LUI
            return InstType::U;
        case 0x6F:  // JAL
            return InstType::J;
        default:
            return InstType::Illegal;
    }
}

// this function will extract the fields from the instruction based on its type.
Fields extract(uint32_t inst, InstType type) {
    // each instruction type has a different layout of fields, so we need to extract the fields based on the type.
    // based off the instruction types table.
    Fields f;
    switch (type) {
        case InstType::R:   
            // there should be rd, rs1, rs2, funct3, funct7; no immediate

            // order follows:
            // funct7 = inst[31:25], rs2 = inst[24:20], rs1 = inst[19:15], funct3 = inst[14:12], rd = inst[11:7], opcode = inst[6:0]
            f.rd = (inst >> 7) & 0x1Fu;
            f.rs1 = (inst >> 15) & 0x1Fu;
            f.rs2 = (inst >> 20) & 0x1Fu;
            f.funct3 = (inst >> 12) & 0x7u;
            f.funct7 = (inst >> 25) & 0x7Fu;
            break;

        case InstType::I:   
            // there should be rd, rs1, funct3, imm[11:0] = inst[31:20]; no rs2 (since these bits are part of the immediate)

            // order follows:
            // imm[11:0] = inst[31:20], rs1 = inst[19:15], funct3 = inst[14:12], rd = inst[11:7], opcode = inst[6:0]
            f.rd = (inst >> 7) & 0x1Fu;
            f.rs1 = (inst >> 15) & 0x1Fu;
            f.funct3 = (inst >> 12) & 0x7u;

            // tells SRAI (0x20) from SRLI (0x00) and I used funct7 because funct7 is also 7 bits wide and is the perfect
            // size to hold the 7 bits of the immediate that are used for SRAI. The other 5 bits of the immediate are in shamt.
            f.funct7 = (inst >> 25) & 0x7Fu;   
            // masked to 5 bits; for SRAI imm[11:5] holds funct7
            f.shamt = (inst >> 20) & 0x1Fu;   

            f.imm = signExtend((inst >> 20) & 0xFFFu, 11);
            break;

        case InstType::S:   
            // there should be rs1, rs2, funct3, imm[11:5] = inst[31:25], imm[4:0] = inst[11:7]

            // order follows:
            // imm[11:5] = inst[31:25], rs2 = inst[24:20], rs1 = inst[19:15], funct3 = inst[14:12], imm[4:0] = inst[11:7], opcode = inst[6:0]
            f.rs1 = (inst >> 15) & 0x1Fu;
            f.rs2 = (inst >> 20) & 0x1Fu;
            f.funct3 = (inst >> 12) & 0x7u;
            f.imm = signExtend((((inst >> 25) & 0x7Fu) << 5) | ((inst >> 7)  & 0x1Fu), 11);
            break;

        case InstType::B:   
            // there should be rs1, rs2, funct3, imm[12|10:5] = inst[31|30:25], imm[4:1|11] = inst[11:8|7]; bit 0 is 0

            // order follows:
            // imm[12|10:5] = inst[31|30:25], rs2 = inst[24:20], rs1 = inst[19:15], funct3 = inst[14:12], imm[4:1|11] = inst[11:8|7], opcode = inst[6:0]
            f.rs1 = (inst >> 15) & 0x1Fu;
            f.rs2 = (inst >> 20) & 0x1Fu;
            f.funct3 = (inst >> 12) & 0x7u;
            f.imm = signExtend((((inst >> 31) & 0x1u)  << 12) | (((inst >> 7)  & 0x1u)  << 11) 
                                | (((inst >> 25) & 0x3Fu) << 5) | (((inst >> 8)  & 0xFu)  << 1), 12);
            break;

        case InstType::U:   
            // there should be rd and imm[31:12]; already in the upper 20 bits.

            // order follows:
            // imm[31:12] = inst[31:12], rd = inst[11:7], opcode = inst[6:0]
            f.rd = (inst >> 7) & 0x1Fu;
            f.imm = inst & 0xFFFFF000u;
            break;

        case InstType::J:   
            // there should be rd; imm[20|10:1|11|19:12] = inst[31|30:21|20|19:12].

            // order follows:
            // imm[20|10:1|11|19:12] = inst[31|30:21|20|19:12], rd = inst[11:7], opcode = inst[6:0]
            f.rd = (inst >> 7) & 0x1Fu;
            f.imm = signExtend((((inst >> 31) & 0x1u)   << 20) | (((inst >> 12) & 0xFFu)  << 12)
                                | (((inst >> 20) & 0x1u)   << 11) | (((inst >> 21) & 0x3FFu) << 1), 20);
            break;

        case InstType::Illegal:   
            // extract nothing and we call it a day
            break;
    }
    return f;
}

// map opcode + funct3 (+ funct7 where needed) to an AluOp, and set memop.
// Returns false if the instruction is illegal because of unsupported encoding, or the extension is off.
bool decodeOp(uint32_t inst, const Fields& f, bool mEnabled, bool aEnabled, AluOp& op, uint8_t& memop) {
    // default: LUI, AUIPC, JAL, JALR, LOAD, STORE, SYSTEM do no real ALU work
    op = AluOp::Add;   
    // 0 = no memory operation
    memop = 0;         

    /* 
    * opcode = identifies the broad instruction category and is used to determine the instruction format (R, I, S, B, U, J)
    * funct3 = selects the specific operation within that category defined by the opcode, and its also 3 bits wide
    * funct7 = further distinguishes between operations that share the same opcode and funct3, often used for R-type instructions, also 7 bits wide
    */

    // first get the opcode again to find the instruction category, then use funct3 and funct7 to determine the specific operation.
    switch (inst & 0x7F) {
        // OP (R-type)
        // funct7 separates ADD/SUB, SRL/SRA, and the M extension
        case 0x33:  
            if (f.funct7 == 0x01) {                  
                // M extension
                // -m off: illegal
                if (!mEnabled) {
                    return false;
                }         
                switch (f.funct3) {
                    case 0: 
                        op = AluOp::Mul;  
                        return true;
                    case 1: 
                        op = AluOp::Mul;  
                        return true;
                    case 2: 
                        op = AluOp::Mul;  
                        return true;
                    case 3: 
                        op = AluOp::Mul;  
                        return true;
                    case 4: 
                        op = AluOp::Div;  
                        return true;
                    case 5: 
                        op = AluOp::DivU; 
                        return true;
                    case 6: 
                        op = AluOp::Rem;  
                        return true;
                    case 7: 
                        op = AluOp::RemU; 
                        return true;
                    default: 
                        return false;           
                }
            }
            if (f.funct7 == 0x00) {
                switch (f.funct3) {
                    case 0: 
                        op = AluOp::Add;         
                        return true;
                    case 1: 
                        op = AluOp::LeftShift;   
                        return true;
                    case 2: 
                        // SLT  (execute checks funct3)
                        op = AluOp::Sub;         
                        return true;   
                    case 3: 
                        // SLTU
                        op = AluOp::Sub;         
                        return true;   
                    case 4: 
                        op = AluOp::Xor;         
                        return true;
                    case 5: 
                        // SRL
                        op = AluOp::RightShiftL; 
                        return true;   
                    case 6: 
                        op = AluOp::Or;          
                        return true;
                    case 7: 
                        op = AluOp::And;         
                        return true;
                }
                return false;
            }
            if (f.funct7 == 0x20) {
                // SUB
                if (f.funct3 == 0) { 
                    op = AluOp::Sub;         
                    return true; 
                }   
                // SRA
                if (f.funct3 == 5) { 
                    op = AluOp::RightShiftA; 
                    return true; 
                }   
            }
            return false;
        

        // OP-IMM (I-type)
        // though I types don't have a funct7 field, i am using it to represent the upper bits for 
        // SRAI/SRLI/SLLI, which are in the same position as funct7 in R-type instructions.
        case 0x13:  
            switch (f.funct3) {
                case 0: 
                    op = AluOp::Add; 
                    return true;
                case 1: 
                    // SLLI
                    op = AluOp::LeftShift; 
                    // make sure that the verification bit is right for SLLI so we know it is SLLI
                    // SLLI’s upper 7 bits must be 0, anything else isn’t a valid RV32 shift
                    return f.funct7 == 0x00;   
                case 2: 
                    // SLTI
                    op = AluOp::Sub; 
                    return true;                     
                case 3: 
                    // SLTIU
                    op = AluOp::Sub; 
                    return true;                     
                case 4: 
                    op = AluOp::Xor; 
                    return true;
                case 5:
                    // SRLI
                    if (f.funct7 == 0x00) { 
                        op = AluOp::RightShiftL; 
                        return true; 
                    }   
                    // SRAI
                    if (f.funct7 == 0x20) { 
                        op = AluOp::RightShiftA; 
                        return true; 
                    }   
                    return false;
                case 6: 
                    op = AluOp::Or;  
                    return true;
                case 7: 
                    op = AluOp::And; 
                    return true;
            }
            return false;

        // LOAD 
        // address = rs1 + imm (Add)
        // memop = 0b0XX, XX = 01 byte, 10 half, 11 word
        case 0x03:  
            switch (f.funct3) {
                // LB, LBU
                case 0: 
                case 4: 
                    memop = 0b001; 
                    return true;   

                // LH, LHU
                case 1: 
                case 5: 
                    memop = 0b010; 
                    return true;   

                // LW
                case 2:         
                    memop = 0b011; 
                    return true;   
            }
            return false;   

        // STORE 
        // address = rs1 + imm (Add). 
        // memop = 0b1XX.
        case 0x23:  
            switch (f.funct3) {
                case 0: 
                    // SB
                    memop = 0b101; 
                    return true;   
                case 1: 
                    // SH
                    memop = 0b110; 
                    return true;   
                case 2: 
                    // SW
                    memop = 0b111; 
                    return true;   
            }
            return false;

        // BRANCH 
        // Uses sub to find out the specific branch instruction. 
        // Execute would then checks funct3 for the condition.
        case 0x63:  
            op = AluOp::Sub;
            return f.funct3 != 2 && f.funct3 != 3;

        // JALR: rs1 + imm
        case 0x67:  
            return f.funct3 == 0;

        case 0x37:  // LUI
        case 0x17:  // AUIPC
        case 0x6F:  // JAL
            return true;

        // SYSTEM
        case 0x73:  
            // ECALL and EBREAK: every other field must be 0
            if (f.funct3 == 0) {
                if (inst == 0x00000073 || inst == 0x00100073) {
                    return true;
                }          
                // SFENCE.VMA
                return f.funct7 == 0x09 && f.rd == 0;              
            }
            return f.funct3 != 4;                                  // the six CSR forms

        // Atomic Memory Operations and they handle words only 
        // funct5 = inst[31:27] = funct7 >> 2 (aq/rl bits ignored)
        case 0x2F: {  
            if (!aEnabled || f.funct3 != 2) {
                return false;
            }
            switch (f.funct7 >> 2) {
                case 0x00:   // amoadd.w
                case 0x01:   // amoswap.w
                case 0x04:   // amoxor.w
                case 0x08:   // amoor.w
                case 0x0C:   // amoand.w
                case 0x10:   // amomin.w
                case 0x14:   // amomax.w
                case 0x18:   // amominu.w
                case 0x1C:   // amomaxu.w
                case 0x03:   // sc.w
                    return true;
                case 0x02:   // lr.w: rs2 must be 0
                    return f.rs2 == 0;
            }
            return false;
        }
    }
    return false;
}

uint32_t DecodeStage::readReg(uint32_t idx) const {
    if (wb != nullptr && idx != 0 && wb->rd == idx) {
        return wb->result;
    }
    return hart.registers.read(idx);
}

void DecodeStage::rising_edge(const Instruction& input) {
    // On the rising edge, we take the input instruction and store it in the next instruction.
    // We also reset the illegalThisCycle flag to false, as we haven't processed the instruction yet.
    // Reset stall flag at the start of the cycle
    next = input;
    illegalThisCycle = false;
    stallThisCycle = false;  

    // Classify the instruction to determine its type. If it's illegal, we emit a bubble and park the HART.
    InstType type = classify(input.inst);
    if (type == InstType::Illegal) {
        // Emit a bubble so nothing downstream acts on garbage, and park next edge.
        next = Instruction{};
        illegalThisCycle = true;
        return;
    }

    // pull the fields out of the instruction word 
    Fields f = extract(input.inst, type);
    uint32_t opcode = input.inst & 0x7F;

    // find the ALU operation and memop. 
    // If the instruction is illegal, we emit a bubble and park the HART.
    AluOp op;
    uint8_t memop;
    if (!decodeOp(input.inst, f, mEnabled, aEnabled, op, memop)) {
        next = Instruction{};          
        illegalThisCycle = true;       
        return;
    }

    uint8_t ctrl = 0;
    if (usesRs1(input.inst)) {
        ctrl |= CTRL_USES_RS1;
    }
    if (usesRs2(input.inst)) {
        ctrl |= CTRL_USES_RS2;
    }
    if (type == InstType::B) {
        ctrl |= CTRL_BRANCH;
    }
    // JAL is the only J-type
    if (type == InstType::J) {
        ctrl |= CTRL_JAL;     
    }
    if (opcode == 0x67) {
        ctrl |= CTRL_JALR;    
    }
    if (opcode == 0x2F) {
        ctrl |= CTRL_AMO;
    }

    // current is the ID/EX latch which should be the instruction executing right now.
    // Both LOADs and AMOs produce their register value in the Memory stage, not Execute.
    bool producerNeedsMem = isLoadMemop(current.memop) || ((current.ctrl & CTRL_AMO) != 0);
    if (producerNeedsMem && current.rd != 0 &&
        ((usesRs1(input.inst) && getrs1RegisterFromOffset(input.inst) == current.rd) ||
        (usesRs2(input.inst) && getrs2RegisterFromOffset(input.inst) == current.rd))) {
        next = Instruction{};      
        stallThisCycle = true;     
        return;
    }

    // EBREAK is a valid RISC-V instruction, so it is a NOP.
    // Keep the pc, replace everything else with a bubble so no later stage can mistake it for an ECALL.
    if (input.inst == 0x00100073) {
        next = Instruction{};
        next.pc = input.pc;
        return;
    }

    // then we finally assign the ALU operation and memory operation to the next instruction.
    next.aluop = static_cast<uint8_t>(op);
    next.memop = memop;

    // hand execute everything it needs so it never has to inspect the instruction word itself.
    // rs1/rs2 are read straight from the instruction bits (not from Fields) because SFENCE.VMA keeps rs2
    // in the I-type immediate position, and stores/branches have no rd.
    next.ctrl = ctrl;
    next.rs1 = static_cast<uint8_t>(getrs1RegisterFromOffset(input.inst));
    next.rs2 = static_cast<uint8_t>(getrs2RegisterFromOffset(input.inst));
    next.funct3 = static_cast<uint8_t>(f.funct3);

    // next we figure out the rest of the fields to populate for the instruction structure.
    // it should be 0 if store and branch, i.e., extract leaves it 0
    next.rd = static_cast<uint8_t>(f.rd);   

    switch (type) {
        // since each category has different fields, we need to handle each one separately to
        // populate the left, right, and disp fields of the next instruction if applicable.
        case InstType::R:
            next.left = readReg(f.rs1);
            next.right = readReg(f.rs2);
            break;

        case InstType::I:
            if (opcode == 0x73 && f.funct3 == 0 && f.funct7 == 0x09) {
                // SFENCE.VMA 
                // rs1, rs2: both are register operands
                next.left = readReg(f.rs1);
                next.right = readReg(f.shamt);   // inst[24:20] = rs2
            } else if (opcode == 0x73 && f.funct3 != 0) {
                // CSR instructions
                // right = unsigned 12-bit CSR number and it isn't sign-extended.
                next.right = input.inst >> 20;

                // csrrw/csrrs/csrrc use rs1's value 
                // csrrwi/csrrsi/csrrci use rs1 field as zimm.
                if (f.funct3 & 0x4) {
                    next.left = f.rs1;
                } else {
                    next.left = readReg(f.rs1);
                }
            } else if (opcode == 0x13 && (f.funct3 == 0x1 || f.funct3 == 0x5)) {
                // SLLI / SRLI / SRAI 
                // the shift amount is only the low 5 bits.
                next.left = readReg(f.rs1);
                next.right = f.shamt;
            } else {
                // OP-IMM, LOAD, JALR (and ECALL)
                // rs1 + sign-extended immediate.
                next.left = readReg(f.rs1);
                next.right = f.imm;
            }
            break;

        case InstType::S:
            // base address
            next.left = readReg(f.rs1);   
            // offset
            next.right = f.imm;
            // value to store
            next.disp = readReg(f.rs2);   
            break;

        case InstType::B:
            // branch offset, added to pc later
            next.left = readReg(f.rs1);
            next.right = readReg(f.rs2);
            next.disp = f.imm;                        
            break;

        case InstType::U:
            // AUIPC uses its own pc; LUI adds to 0
            if (opcode == 0x17) {
                next.left = input.pc;
            } else {
                next.left = 0;
            }
            next.right = f.imm;
            break;

        case InstType::J:
            // jump offset; the ALU does nothing for JAL
            next.disp = f.imm;                        
            break;

        case InstType::Illegal:
            break;   
    }

    return;
}

void DecodeStage::falling_edge(bool squash, bool hold) {
    if (hold) {
        // if the pipeline is held, we don't update the current instruction or the PC.
        return;
    }

    if (squash) {
        // if the pipeline is squashed, we don't update the current instruction or the PC.
        current = Instruction{};
        return;
    }

    // don't stall here on load hazard, because the stall is handled in the fetch stage.
    current = next;
    if (illegalThisCycle) {
        hart.park(ParkReason::IllegalInstruction);
    }

    return;
}

const Instruction& DecodeStage::output() const { 
    return current; 
}

bool DecodeStage::stalled() const {
    return stallThisCycle;
}