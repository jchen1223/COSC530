/*
 * Jeffrey Chen
 * 11/22/2026
 * Handles syscalls, csr instructions, and the writeback stage of the instruction pipeline.
 * Also has the machine to track all the harts.
 */

#include "writeback.hpp"

#include <poll.h>
#include <unistd.h>
#include <stdexcept>

// Remembers which HART this stage belongs to and which Machine services its system calls.
WritebackStage::WritebackStage(Hart& h, uint32_t id, Machine& m) : hart(h), hartId(id), machine(m) {
    // silence unused stuff.
    (void)hartId;
}

// double checks to make sure the csr is valid.
static bool csrExists(uint32_t a) {
    switch (a) {
        case 0xF14: 
        case 0x180: 
        case 0xC00: 
        case 0xC80: 
        case 0xC01: 
        case 0xC81: 
        case 0xC02: 
        case 0xC82:
            return true;
        default:
            return false;
    }
}

// only satp is writable. the rest of the csr registers are read-only
static bool csrWritable(uint32_t a) { 
    return a == 0x180; 
}   

// works out what the CSR instruction in writeback does
void WritebackStage::decodeCsr() {
    
    // rd gets the old csr value. 

    // csrrw/csrrwi always writes.

    // csrrs/csrrc and immediate forms only write when the rs1 field is non-zero 
    // so "csrr rd, csr" (= csrrs rd, csr, x0) is a pure read and is legal on read-only CSRs. 

    // an unknown csr, or a write to a read-only one, is an illegal instruction

    // set our flag so we don't have to recheck/redecode it.
    csrOp = true;
    csrAddress = current.right & 0xFFFu;

    // bit 2 set = immediate form
    // decoding funct3 
    // if funct3 is any of these numbers then we know what instruction.
    // 1 == csrrw  
    // 2 == csrrs  
    // 3 == csrrc  
    // 5 == csrrwi  
    // 6 == csrrsi  
    // 7 == csrrci   
    const uint32_t funct3 = (current.inst >> 12) & 0x7u;

    // decode already put the CSR number in right and either rs1's value or the 5-bit zimm in left
    // get the register
    const uint32_t rs1Field = (current.inst >> 15) & 0x1Fu;
    // get the value inside register.
    const uint32_t operand = current.left;

    if (!csrExists(csrAddress)) {
        csrIllegalFlag = true;
        return;
    }

    csrOld = hart.getCSRregister(csrAddress);
    switch (funct3 & 0x3u) {
        // write
        case 1:  
            csrNew = operand;            
            csrDoWrite = true;           
            break;   

        // set bits
        case 2:  
            csrNew = csrOld | operand;   
            csrDoWrite = rs1Field != 0;  
            break;   
 
        // clear bits
        default: 
            csrNew = csrOld & ~operand;  
            csrDoWrite = rs1Field != 0;  
            break;   
    }

    if (csrDoWrite && !csrWritable(csrAddress)) {
        csrIllegalFlag = true;
        csrDoWrite = false;
    }

    return;
}

// reads from the MEM/WB latch and the register file.
// it is only written on the falling edge so it is safe next to every other stage's rising edge.

// for an ECALL it records the syscall request. the Machine decides the result between the edges. Nothing visible changes here.
void WritebackStage::rising_edge(const Instruction& memwb) {
    // set everything up.
    current = memwb;
    // make request have a new suscallrequest struct.
    request = SyscallRequest{};
    hasReturn = false;
    returnValue = 0;

    csrOp = false;
    csrIllegalFlag = false;
    csrDoWrite = false;

    // if it is a csr instruction then we decode it
    if (isCsrInstruction(current)) {
        decodeCsr();
    
    // or if it is an ecall instruction, then we also decode it and set everything.
    } else if (isEcall(current)) {
        request.valid = true;

        // 17 is a7
        request.number = hart.registers.read(17);   
        request.a0 = hart.registers.read(10);
        request.a1 = hart.registers.read(11);
        request.a2 = hart.registers.read(12);
        request.a3 = hart.registers.read(13);
        request.a4 = hart.registers.read(14);
        request.a5 = hart.registers.read(15);
        request.a6 = hart.registers.read(16);
    }
}

// commits this HART's own result. 
void WritebackStage::falling_edge() {

    // instructions with no destination (branches, stores, bubbles) carry rd = 0, so writeback writes for every
    // instruction and relies on x0 discarding all attempts to change the x0 value.

    if (csrOp) {
        // retire means an instruction finished executing and permanently commits its results to the rgeisters or memory.

        // an illegal CSR instruction retires nothing aka the instruction is canceled before it can make any changes
        // the Machine parks the HART at the end of the tick.
        if (csrIllegalFlag) {
            return;
        }

        // rd receives the old CSR value, then the CSR is updated 
        // satp is ignored by the Hart when -mmu is off.
        hart.registers.write(current.rd, csrOld);
        if (csrDoWrite) {
            hart.setCSRregister(csrAddress, csrNew);
        }
        return;
    }
    if (request.valid) {
        // ECALL 
        // rd is 0 and result is meaningless. 
        // only the syscall's return value (if any) lands, in a0.

        // every other register stays untouched after a system call like ecall, 
        // except a0 (x10), which receives the result returned by the operating system kernel.
        if (hasReturn) {
            hart.registers.write(10, returnValue);
        }
        return;
    }

    // all writes go through Registers::write so x0 discards them.
    hart.registers.write(current.rd, current.result);
}

// gives us the details about the syscall
const SyscallRequest& WritebackStage::syscall() const { 
    return request; 
}

void WritebackStage::setReturn(uint32_t value) { 
    hasReturn = true; 
    returnValue = value; 
}

bool WritebackStage::csrIllegal() const { 
    return csrIllegalFlag; 
}

// Machine

// opens the -o file if one was given. "" (flag absent) and "-" both mean standard output.
Machine::Machine(const Config& config) {
    if (!config.output_file.empty() && config.output_file != "-") {
        out = std::fopen(config.output_file.c_str(), "wb");
        if (out == nullptr) {
            throw std::runtime_error("cannot open output file: " + config.output_file);
        }
        ownsOut = true;
    }
}

// flushes and closes the output file (stdout is only flushed).
Machine::~Machine() {
    flush();
    if (ownsOut && out != nullptr) {
        std::fclose(out);
    }
}

// registers a HART; its index in the vectors is its id, which is also the service order.
void Machine::attach(Hart& h, WritebackStage& s) {
    harts.push_back(&h);
    stages.push_back(&s);

    // emplace back is like the same as push_back() just constructs it at the end of the container.
    // so we don't need to make a object and then push it back.
    pending.emplace_back();
}

// flushes the output stream under the I/O lock.
void Machine::flush() {
    std::lock_guard<std::mutex> lock(ioMutex);
    if (out != nullptr) {
        std::fflush(out);
    }
}

// putchar writes the low 8 bits of a0 to stdout / the -o file under the I/O lock. 
uint32_t Machine::doPutchar(uint32_t value) {
    std::lock_guard<std::mutex> lock(ioMutex);

    // Flushed every time so the output survives however the machine ends. 
    std::fputc(static_cast<int>(value & 0xFFu), out);
    std::fflush(out);

    // Returns a0 unchanged 
    // putchar has no return value.
    return value;
}

// getchar takes the next byte of standard input without ever blocking. 
uint32_t Machine::doGetchar() {
    // Holds the I/O lock so two HARTs cannot split a read.
    std::lock_guard<std::mutex> lock(ioMutex);
    
    // poll() with a zero timeout asks is a byte available right now?
    // if not (or at end of input / on error) the answer is -1. 
    struct pollfd p;

    // Reading file descriptor 0 directly avoids mixing with C++ stream buffering. 
    p.fd = 0;
    p.events = POLLIN;
    p.revents = 0;
    if (poll(&p, 1, 0) > 0 && (p.revents & POLLIN)) {
        unsigned char c = 0;
        if (read(0, &c, 1) == 1) {
            return static_cast<uint32_t>(c);
        }
    }
    return 0xFFFFFFFFu;
}

// Maps a HART's parked flag and reason to the number hart_status returns.
uint32_t Machine::statusOf(bool parked, ParkReason reason) {
    if (!parked) {
        return 0;
    }
    switch (reason) {
        case ParkReason::Stopped:            
            return 1;

        // AMO/STORE page fault
        case ParkReason::StorePageFault:     
            return 2;   
        case ParkReason::LoadPageFault:      
            return 3;

        // FETCH page fault
        case ParkReason::InstrPageFault:     
            return 4;   
        case ParkReason::IllegalInstruction: 
            return 5;

        case ParkReason::InstrAccessFault:
        case ParkReason::LoadAccessFault:
        case ParkReason::StoreAccessFault:   
            return 6;

        case ParkReason::None:               
            return 0;
    }
    return 0;
}

// services every system call in writeback this tick, in ascending HART id.
void Machine::serviceSyscalls() {
    // runs on HART 0's fetch thread (the coordinator) between two barrier arrivals, so every other stage thread is waiting.
    
    // it must not change any HART's pc / registers / parked flag (those are applied later, at the end of the tick); 
    // instead it keeps its own view of who is parked so that two calls in the same tick see each other's effects in a fixed order.
    
    // e.g. HART 0 start_hart(2) and HART 1 start_hart(2) in one tick would make it so that HART 0 wins and gets 1, HART 1 sees
    // HART 2 already running and gets 0, every run.

    // number of harts
    const uint32_t n = static_cast<uint32_t>(harts.size());

    // parallel vectors so we can allign the parked hart with its reason.
    std::vector<bool> parked(n);
    std::vector<ParkReason> reason(n);
    for (uint32_t i = 0; i < n; i++) {
        parked[i] = harts[i]->parked;
        reason[i] = harts[i]->parkReason;
        pending[i] = Pending{};
    }

    for (uint32_t id = 0; id < n; id++) {
        // stages is all the harts or threads who are on the write back stage.
        // we just check if they need to be parked.
        if (stages[id]->csrIllegal()) {
            pending[id].action = Action::Illegal;
            parked[id] = true;
            reason[id] = ParkReason::IllegalInstruction;
            continue;
        }

        const SyscallRequest& r = stages[id]->syscall();
        if (!r.valid) {
            continue;
        }

        // HART ids arrive in a register as 32-bit values
        // ids >= n and negative ids are illegal
        const int32_t target = static_cast<int32_t>(r.a0);
        const bool targetValid = target >= 0 && static_cast<uint32_t>(target) < n;

        switch (r.number) {
            case Syscall::exit:
                // If multiple threads exit on the same tick, the lowest ID wins and sets the exit code.
                // Keep running so the other threads still get to finish their system calls for this tick.
                if (!haltFlag) {
                    haltFlag = true;
                    code = static_cast<int32_t>(r.a0);
                }
                break;

            case Syscall::putchar:
                stages[id]->setReturn(doPutchar(r.a0));
                break;

            case Syscall::getchar:
                stages[id]->setReturn(doGetchar());
                break;

            case Syscall::startHart:
                if (!targetValid || !parked[static_cast<uint32_t>(target)]) {
                    // illegal id, or the HART is already running therefore it is an error and we ignore the request
                    stages[id]->setReturn(0);
                } else {
                    const uint32_t t = static_cast<uint32_t>(target);
                    pending[t].action = Action::Wake;
                    pending[t].satp = r.a1;
                    pending[t].pc = r.a2;
                    pending[t].arg = r.a3;
                    parked[t] = false;
                    reason[t] = ParkReason::None;
                    stages[id]->setReturn(1);
                }
                break;

            case Syscall::stopHart:
                // Stops the caller. 
                // It is allowed to stop itself and it re-parks at the end of this instruction.
                pending[id].action = Action::Stop;
                parked[id] = true;
                reason[id] = ParkReason::Stopped;
                break;

            case Syscall::hartStatus:
                if (targetValid) {
                    const uint32_t t = static_cast<uint32_t>(target);
                    stages[id]->setReturn(statusOf(parked[t], reason[t]));
                } else {
                    // set the return to -1 since the HART does not exist
                    stages[id]->setReturn(0xFFFFFFFFu);   
                }
                break;

            default:
                stages[id]->setReturn(SYSCALL_INVALID);
                break;
        }
    }
}

// end of the clock cycle or tick. it runs on one thread, so it's safe to modify any HART's data
void Machine::endOfTick() {
    for (uint32_t i = 0; i < harts.size(); i++) {
        Hart& h = *harts[i];
        // handle stop_hart 
        // pauses the HART that asked to stop and mark its reason as Stopped.
        if (pending[i].action == Action::Stop) {
            h.park(ParkReason::Stopped);
        
        } else if (pending[i].action == Action::Illegal) {
            h.park(ParkReason::IllegalInstruction);
        
        // handle start_hart
        // wake up the target HART by setting its memory map (satp), starting  address (pc), and argument register (a3). 
        
        // until now it was just running empty cycles aka bubbles but it will 
        // start running real instructions on the next clock cycle.
        } else if (pending[i].action == Action::Wake) {
            // ignored when -mmu off (satp is hardwired to 0)
            h.setCSRregister(0x180, pending[i].satp);   
            h.pc = pending[i].pc;

            // the opaque value arrives in a3
            h.registers.write(13, pending[i].arg);      
            h.parked = false;
            h.parkReason = ParkReason::None;
        }
        pending[i] = Pending{};
    }

    // check if the program should end and shut down the machine if exit() was called, or if all HARTs are paused. 
    // if all HARTs paused normally via stop_hart then exit with code 0. 
    // else if any HART crashed (fault or illegal instruction), exit with code 1.
    if (haltFlag) {
        return;
    }

    bool anyRunning = false;
    anyFault = false;
   
    for (const Hart* h : harts) {
        if (!h->parked) {
            anyRunning = true;
        } else if (isFault(h->parkReason)) {
            anyFault = true;
        }
    }
    
    if (!anyRunning) {
        haltFlag = true;
        code = anyFault ? 1 : 0;
    }

    return;
}

// A stage encountered a runtime error or threw 
// e.g. an out-of-range register index 
// so we need to stop everything cleanly with exit code 1.
void Machine::fail() {
    haltFlag = true;
    code = 1;
}