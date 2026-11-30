#ifndef WRITEBACK_HPP
#define WRITEBACK_HPP

/*
 * Part VII: the Writeback stage and the system-call machinery.
 *
 * Two classes live here:
 *
 * WritebackStage  
 * one per HART. Its rising edge looks at the instruction in the MEM/WB latch and, if it is
 * an ECALL, then it reads the syscall number and arguments out of the register file. Its falling
 * edge commits the result into rd through Registers::write, so x0 stays zero, or, for an ECALL, writes the syscall's return value into a0.
 *
 * Machine         
 * ONE per virtual machine, shared by every HART. It is the serialization point for everything
 * that touches more than one HART. I like to think of it as the manager of all the harts.
 *
 * Two HARTs can execute ECALL in the same tick, and the answer one of them gets (for
 * example the return value of hart_status, or whether start_hart finds its target already running) can depend
 * on what the other one did. The write up wants those side effects serviced in ascending HART id so the output is
 * reproducible. 
 * 
 * 
 */

#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>
#include "../config/config.hpp"
#include "../pipeline/pipeline.hpp"
#include "../registers/registers.hpp"

// system call numbers 
// the value the program puts in a7 / x17 is the syscall id number.
namespace Syscall {
    constexpr uint32_t exit = 0x00;
    constexpr uint32_t putchar = 0x10;
    constexpr uint32_t getchar = 0x11;
    constexpr uint32_t startHart = 0x20;
    constexpr uint32_t stopHart = 0x21;
    constexpr uint32_t hartStatus = 0x22;
}

// value placed in a0 for any system call number we do not implement.
constexpr uint32_t SYSCALL_INVALID = 0xDEADBEEFu;

// encoding of ECALL. decode turns EBREAK into a bubble, so this exact word is the only ECALL.
constexpr uint32_t ECALL_INSTRUCTION = 0x00000073u;

// true when the latch holds an ECALL. the writeback stage uses it to know when to run a system call.
inline bool isEcall(const Instruction& i) { 
    return i.inst == ECALL_INSTRUCTION; 
}

// check if it is one of the six Zicsr instructions (csrrw, csrrs, csrrc, csrrwi, csrrsi, csrrci)
inline bool isCsrInstruction(const Instruction& i) {
    const uint32_t funct3 = (i.inst >> 12) & 0x7u;

    // SYSTEM opcode with a funct3 other than 0 (ECALL/EBREAK/SFENCE.VMA) or 4 (reserved) are the six Zicsr instructions.
    return (i.inst & 0x7Fu) == 0x73u && funct3 != 0 && funct3 != 4;
}

// ECALL and the CSR instructions execute in writeback and have side effects beyond rd, so the driver keeps
// younger instructions out of the pipeline behind them aka serializing instructions. 

// serializing instructions is to prevent the younger instructions from having stale data. like for instance,
// a syscall like ecall can update something globally, therefore the instruction in the pipeline already would 
// be using stale data. so we have to prevent that by serializing the instructions. 

// That also means a CSR read never needs forwarding since the next instruction is not even 
// fetched until the CSR instruction has retired.
inline bool isSerializing(const Instruction& i) { 
    return isEcall(i) || isCsrInstruction(i); 
}

// what writeback captured from the register file when an ECALL reached it.
struct SyscallRequest {
    bool valid = false;     // true only in a tick where an ECALL is in writeback
    uint32_t number = 0;    // a7 (x17)
    uint32_t a0 = 0;        // a0..a6 (x10..x16) are all captured, as the write-up's ABI says
    uint32_t a1 = 0;        // the implemented calls only use a0..a3
    uint32_t a2 = 0;
    uint32_t a3 = 0;
    uint32_t a4 = 0;
    uint32_t a5 = 0;
    uint32_t a6 = 0;
};

// need this so that writeback stage can compile since it is defined underneath writeback and machine needs 
// write back to exist.
class Machine;

class WritebackStage {
    private:
        Hart& hart;
        uint32_t hartId;
        Machine& machine;

        // Copy of the MEM/WB latch taken on the rising edge. The falling edge commits this copy so it does not
        // matter that the MEM stage replaces its latch later in the same tick.
        Instruction current;

        SyscallRequest request;

        // the CSR instruction captured on the rising edge. 
        bool csrOp = false;
        // unknown CSR, or a write to a read-only CSR: the HART parks as illegal instruction
        bool csrIllegalFlag = false;   
        bool csrDoWrite = false;
        uint32_t csrAddress = 0;
        uint32_t csrOld = 0;
        uint32_t csrNew = 0;

        // dilled in by Machine::serviceSyscalls() between the two edges.
        bool hasReturn = false;
        uint32_t returnValue = 0;

        // works out the CSR instruction in writeback (see writeback.cpp).
        void decodeCsr();

    public:
        WritebackStage(Hart& h, uint32_t id, Machine& m);

        // The old value is read on the rising edge, the new
        // value is written on the falling edge, like every other architectural write.
        // Rising edge: capture the MEM/WB instruction and, for an ECALL, the syscall number and arguments.
        // Changes no architectural state.
        void rising_edge(const Instruction& memwb);

        // falling edge: write rd, or a0 for a syscall, into this HART's register file.
        void falling_edge();

        // used by Machine, single threaded, between the edges
        const SyscallRequest& syscall() const;

        void setReturn(uint32_t value);

        // true when the CSR instruction now in writeback is illegal; Machine then parks the HART.
        bool csrIllegal() const;
};

class Machine {
    public:
        // tick == clock cycle 
        // one tick == 1 rising edge, 1 falling edge
        // end of tick, endOfTick(), refers to the coordinator step (HART 0's fetch thread, main.cpp) that runs right after the falling edges finish.

        // what the endOfTick() must do to a HART 
        // a later request in the same tick overrides an earlier one because requests are handled in ascending HART id.
        enum class Action : uint8_t { 
            None, 
            Stop, 
            Wake, 
            Illegal 
        };

    private:
        struct Pending {
            Action action = Action::None;
            uint32_t satp = 0;
            uint32_t pc = 0;
            uint32_t arg = 0;
        };

        std::vector<Hart*> harts;
        std::vector<WritebackStage*> stages;
        std::vector<Pending> pending;

        // shared I/O lock 
        // every putchar/getchar goes through it so one character is never split.
        std::mutex ioMutex;
        FILE* out = stdout;
        bool ownsOut = false;

        bool haltFlag = false;
        int32_t code = 0;
        bool anyFault = false;

        // true when this HART is, or is about to become, parked by something other than stop_hart.
        static bool isFault(ParkReason r) { 
            return r != ParkReason::None && r != ParkReason::Stopped; 
        }

        uint32_t doPutchar(uint32_t value);
        uint32_t doGetchar();

    public:
        explicit Machine(const Config& config);
        ~Machine();

        // prevent the machine from ever being copied. 
        Machine(const Machine&) = delete;
        Machine& operator=(const Machine&) = delete;

        // registers a HART and its writeback stage. Must be called for ids 0..n-1 in order before the clock starts.
        void attach(Hart& h, WritebackStage& s);

        // services every ECALL that is in writeback this tick, in ascending HART id. Coordinator thread only (HART 0's fetch thread, between two barrier arrivals).
        void serviceSyscalls();

        // true when this HART is going to be parked at the end of this tick or clock cycle 
        // e.g. stop_hart accepted, or an illegal CSR instruction
        // the driver uses it to keep the instruction fetched in the same tick out of the pipeline.
        bool parkPending(uint32_t id) const {
            return id < pending.size() && (pending[id].action == Action::Stop || pending[id].action == Action::Illegal);
        }

        // applies stop/start to the HARTs and evaluates the termination rules. 
        // coordinator thread only aka after the falling edges of the writeback stages of ALL the harts are done.
        void endOfTick();

        // called by the driver when a stage threw
        // halts the machine with exit code 1.
        void fail();

        // true once the machine must stop. 
        // this variable is only ever changed between clock cycles while all threads are paused at the barrier
        // checkpoint. 
        // that way, when the threads resume, every thread sees the exact same value at the 
        // exact same time and they all stop their loops together cleanly.
        bool halted() const { 
            return haltFlag; 
        }
        int32_t exitCode() const { 
            return code; 
        }

        // flushes the output stream (stdout or the -o file).
        void flush();

        // the value hart_status reports for a HART in the given state (-1 = no such HART is handled by the caller).
        static uint32_t statusOf(bool parked, ParkReason reason);
};

#endif