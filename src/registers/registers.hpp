#ifndef REGISTERS_HPP
#define REGISTERS_HPP

#include <array>
#include <cstdint>
#include <cstdio>
#include "../config/config.hpp"


class Registers {
    private:

        // x0 is the zero register and is hardwired to 0. 
        // x1 is the return address register and is used to store the return address for function calls.
        // x2 is the stack pointer register and is used to point to the top of the
        // Then there is also the program counter register which is not part of the 32 registers, but is used to point to the next instruction to be executed.
        std::array<uint32_t, 32> regs;

    public:
        // Constructor 
        // This is where the x0 will be initialized to 0. 
        Registers();

        // Write API
        void write(uint32_t index, uint32_t value);

        // Read API
        // Need the const at the end so the read doesn't modify the state of the registers or the fields inside the class/struct.
        // const at the beginning of the function means the function return type cannot be modified.
        uint32_t read(uint32_t index) const;

        // Dump the registers to the console or basically print the array.
        void dumpArray() const;

};

// Why a HART was parked. Read later by the hart_status system call.
enum class ParkReason : uint8_t {
    None = 0,
    InstrAccessFault,   // fetch address outside RAM
    InstrPageFault,     // SV32 translation failed during fetch
    IllegalInstruction, // e.g. write to a read-only CSR
    
    LoadAccessFault,    // load address outside RAM
    StoreAccessFault,   // store/AMO address outside RAM
    LoadPageFault,      // SV32 translation failed during load
    StorePageFault,     // SV32 translation failed during store/AMO
    Stopped             // parked by the stop_hart system call (Part VII); appended last so older values keep their numbers
};

class Hart {
    private:
        // decided to make this a variable so we don't always have to refer to config.mmu to check if the MMU is enabled or not. 
        // This way we can just check this variable instead of checking the config struct every time.
        bool mmu_enabled;
        // csr registers are like they general term for these registers

        uint32_t mhartid;     // read only; Hardware thread ID (numbered 0 to num_harts - 1)
        uint32_t satp;        // read write; Supervisor address translation and protection (for MMU).
        uint32_t time;        // read only; lower 32 bits of the UNIX time clock
        uint32_t timeh;       // read only; upper 32 bits of the UNIX time clock
        uint32_t cycle;       // read only; lower 32 bits of the cycle counter
        uint32_t cycleh;      // read only; upper 32 bits of the cycle counter
        uint32_t instret;     // read only; lower 32 bits of the number of executed instructions for this HART.
        uint32_t instreth;    // read only; upper 32 bits of the number of executed instructions for this HART.

    public:
        Registers registers;    // the 32 registers each hart should have.
        uint32_t pc;            // program counter

        // if true then PC frozen, and fetch emits NOPs
        bool parked = false;                  
        // reason for the HART to is parked
        ParkReason parkReason = ParkReason::None; 
        void park(ParkReason reason) { parked = true; parkReason = reason; }

        Hart(Config config, uint32_t hart_id);

        // read function for the csr registers. basically a getter.
        uint32_t getCSRregister(uint32_t csr_address);
        
        // write function for the csr registers. basically a setter.
        void setCSRregister(uint32_t csr_address, uint32_t value);

        // these two functions are used to increment the cycle and instret registers.
        // they need to represent a uint64_t value, but since the registers are only 32 bits, we need to split the value into two 32 bit registers.
        void incrementTickCycle();

        void incrementInstret();

        void updateTimeRegisters();
};  

#endif