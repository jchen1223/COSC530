#include "memstage.hpp"
#include "../pipeline/hazard.hpp"
#include "../sign_extend.hpp"

// constructor to initialize everything
// also passed in the hartId so I don't need to constantly call this getCSRregister api.
MemStage::MemStage(Hart& h, MemSystem& s, Mmu& m) : hart(h), sys(s), mmu(m), hartId(h.getCSRregister(0xF14)) {
    // the page-table walker reads through the caches
    // so we need to attach the mmu to the memsystem.
    mmu.attach(&sys);
}

// this function will help us find the byte size of the data we are looking for.
// memop is 0b0XX (load) or 0b1XX (store). XX = 01 byte, 10 halfword, 11 word.
static uint32_t widthFromMemop(uint8_t memop) {
    switch (memop & 0b011) {
        case 0b01:
            return 1;
        case 0b10:
            return 2;
        default:
            return 4;
    }
}

// grabs the atomic operation from the funct5
// funct5 (inst[31:27]) of an AMO. aq/rl bits (26:25) are ignored. 
// it also returns false for LR/SC/unknown.
static bool amoOpFromFunct5(uint32_t funct5, AmoOp& op) {
    switch (funct5) {
        case 0x00:
            op = AmoOp::Add;
            return true;
        case 0x01:
            op = AmoOp::Swap;
            return true;
        case 0x04:
            op = AmoOp::Xor;
            return true;
        case 0x08:
            op = AmoOp::Or;
            return true;
        case 0x0C:
            op = AmoOp::And;
            return true;
        case 0x10:
            op = AmoOp::Min;
            return true;
        case 0x14:
            op = AmoOp::Max;
            return true;
        case 0x18:
            op = AmoOp::MinU;
            return true;
        case 0x1C:
            op = AmoOp::MaxU;
            return true;
        default:
            return false;
    }
}

// helper to set the fault flag to true and the reason 
// faulting makes it so that the instruction is repeated again. 
// the instruction is changed to a bubble, the program counter doesn't move either.
void MemStage::fault(const Instruction& input, ParkReason reason) {
    faultThisCycle = true;
    faultReason = reason;
    next = Instruction{};
    next.pc = input.pc;
}

// misses is the number of cache levels that missed. so each cache level miss costs a cycle, and the instruction is held
// back aka stalled for that long and also released with the result it already has so it doesn't skip instructions.
// e.g. if we find our data in l3 cache, then our misses = 2. because we had to transverse the l1 and l2 cache.
void MemStage::finishAccess(uint32_t misses) {
    if (misses > 0) {
        busy = true;
        stallLeft = misses;
        finished = next;
        stallThisCycle = true;
    }
}

void MemStage::rising_edge(const Instruction& input) {
    faultThisCycle = false;
    faultReason = ParkReason::None;
    stallThisCycle = false;

    // waiting out a miss. the EX/MEM latch is held, so input is the same instruction as last tick.
    // we need to check if it is busy to prevent it from trying to re examine the same input instruction.
    // so if we have an input instruction and it becomes busy trying to get it from say the cache or something,
    // if we didn't have busy then we would re prompt / redo the same input instruction effectively doing the same
    // input instruction again.
    if (busy) {
        stallLeft--;
        if (stallLeft > 0) {
            stallThisCycle = true;
        } else {
            busy = false;
            next = finished;
        }
        return;
    }

    // pass the instruction straight through. 
    // if it is a non-memory instructions then we leave it untouched.
    next = input;

    // SFENCE.VMA (SYSTEM, funct3 0, funct7 0x09)
    // if rs1 == x0 then we flush the whole TLB, otherwise we flush only the
    // page of the address in rs1 left should hold the forwarded value. 
    // and a disabled TLB makes this a no-op.
    if ((input.inst & 0x7F) == 0x73 && input.funct3 == 0 && (input.inst >> 25) == 0x09) {
        mmu.sfenceVma(input.rs1 == 0, input.left);
        return;
    }

    // check whether our operation is amo, load, or store.
    bool isAmo = (input.ctrl & CTRL_AMO) != 0;
    bool isLoad = isLoadMemop(input.memop);
    bool isStore = isStoreMemop(input.memop);
    if (!isAmo && !isLoad && !isStore) {
        return;
    }

    uint32_t paddr = 0;
    uint32_t misses = 0;
    ParkReason reason = ParkReason::None;

    if (isLoad) {
        // execute's ALU already computed rs1 + imm into result.
        uint32_t width = widthFromMemop(input.memop);
        if (!sys.translate(mmu, input.result, width, AccessType::Load, paddr, reason, misses)) {
            fault(input, reason);
            return;
        }
        uint32_t value = sys.read(hartId, paddr, width, misses);

        // funct3: 0 LB, 1 LH, 2 LW, 4 LBU, 5 LHU. Signed forms use the Part I signExtend().
        switch (input.funct3) {
            case 0x0:
                value = signExtend(value, 7);
                break;
            case 0x1:
                value = signExtend(value, 15);
                break;
            default:
                // LW, LBU and LHU are already zero-extended
                break;
        }
        // overwrite result; writeback puts it in rd
        next.result = value;
        finishAccess(misses);
        return;
    }

    if (isStore) {
        uint32_t width = widthFromMemop(input.memop);
        if (!sys.translate(mmu, input.result, width, AccessType::Store, paddr, reason, misses)) {
            fault(input, reason);
            return;
        }
        // disp holds strval. Only the low `width` bytes are written.
        sys.write(hartId, paddr, width, input.disp, misses);
        finishAccess(misses);
        return;
    }

    // amo, lr, sc all share the same opcode. 
    // executes forwarded rs1 into left and rs2 into right.
    uint32_t funct5 = (input.inst >> 27) & 0x1Fu;
    bool isLr = (funct5 == 0x02);
    bool isSc = (funct5 == 0x03);
    AmoOp op = AmoOp::Add;
    if (!isLr && !isSc && !amoOpFromFunct5(funct5, op)) {
        // decode already rejects unknown AMOs
        // so we can leave it alone
        return;
    }

    // lr is a read, so it faults as a load. 
    // sc and every amo writes, so they fault as store/AMO.
    AccessType type = isLr ? AccessType::Load : AccessType::Store;

    // a misaligned amo/lr/sc is an access fault.
    if ((input.left & 0x3u) != 0) {
        fault(input, isLr ? ParkReason::LoadAccessFault : ParkReason::StoreAccessFault);
        return;
    }
    if (!sys.translate(mmu, input.left, 4, type, paddr, reason, misses)) {
        fault(input, reason);
        return;
    }

    if (isLr) {
        next.result = sys.loadReserved(hartId, paddr, misses);
    } else if (isSc) {
        // rd gets 0 on success and 1 on failure
        next.result = sys.storeConditional(hartId, paddr, input.right, misses) ? 0u : 1u;
    } else {
        // rd gets the old memory value
        next.result = sys.amo(hartId, paddr, input.right, op, misses);
    }
    finishAccess(misses);
}

void MemStage::falling_edge() {
    // on a fault, the instruction never reaches writeback. 
    // but we park the HART and publish a bubble.
    if (faultThisCycle) {
        current = Instruction{};
        hart.park(faultReason);
        return;
    }

    // if we are stalling, then we publish a bubble so writeback does nothing.
    if (stallThisCycle) {
        current = Instruction{};
        return;
    }

    current = next;
}

const Instruction& MemStage::output() const {
    return current;
}