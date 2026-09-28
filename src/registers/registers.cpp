/*
* Jeffrey Chen
* 9/20/2026
* Defines the functions for the registers class and the hart class.
*/

#include "registers.hpp"
#include <stdexcept>
#include <chrono>

using namespace std;

Registers::Registers() {
    // Initialize all registers to 0
    regs.fill(0); 
}

void Registers::write(uint32_t index, uint32_t value) {
    if (index >= regs.size()) {
        throw std::out_of_range("Register index out of range");
    }
    if (index == 0) {
        return; // x0 is always 0
    }
    regs[index] = value;
}

uint32_t Registers::read(uint32_t index) const {
    if (index >= regs.size()) {
        throw std::out_of_range("Register index out of range");
    }

    // enforce the x0 register to always return 0, even if we can't write to it.
    if (index == 0) {
        return 0; 
    }
    return regs[index];
}

void Registers::dumpArray() const {
    for (size_t i = 0; i < regs.size(); ++i) {
        printf("x%02zu: 0x%08X\n", i, regs[i]);
    }
}

Hart::Hart(Config config, uint32_t hart_id) {
    // Initialize the hartid based on the configuration.
    mhartid = hart_id;

    /*
    // Initialize the x2 register, the sp or stack pointer register.
    // Make the stack pointer alligned by 16 bytes.

    // Since the config.mem is uint64_t, then we need to bitmask it with something that also is 64 bits. 
    // Therefore we use 0xFULL which is 0x000000000000000FULL, where ULL is the suffix for unsigned long long. 
    // We need the ULL because otherwise the compiler will try to fix the value to be a 32 bit value (an int) due to 0xF being a 32 bit value. 
    // So this can be some undefined behavior since it will upcast the 32 bit value to a 64 bit value and then do the bitwise AND operation.
    // Then we flip the bits with the ~ operator to get 0xFFFFFFFFFFFFFFF0ULL, which is 64 bits of 1's except for the last 4 bits which are 0's.
    // The first 4 bits are 0's because bits 3, 2, 1, and 0 represent the number 8, 4, 2, and 1 which are not multiples of 16.
    // Every other bit after is a multiple of 16 therefore if we want it to be 16 byte alligned. Then all the other bits needs to be on.
    // Finally, we actually do the AND operation and it should then give us the magnitude of the memory size that is a multiple of 16. 

    uint32_t sp_value = static_cast<uint32_t>(config.mem & ~0xFULL);
    registers.write(2, sp_value);
    */

    // Initialize satp
    mmu_enabled = (config.mmu == "on");
    satp = 0; // Assuming MMU is off by default. If MMU is on, this will be set later.

    // Initialize time and timeh registers to the current UNIX time.
    updateTimeRegisters(); 

    // These values are initialized to 0, but they will be incremented as the hart executes instructions and cycles.
    cycle = 0;   
    cycleh = 0;  
    instret = 0; 
    instreth = 0;
}

/*
* uint32_t MHARTID  = 0xF14;
* uint32_t SATP     = 0x180;
* uint32_t CYCLE    = 0xC00;
* uint32_t CYCLEH   = 0xC80;
* uint32_t TIME     = 0xC01;
* uint32_t TIMEH    = 0xC81;
* uint32_t INSTRET  = 0xC02;
* uint32_t INSTRETH = 0xC82;
*/

uint32_t Hart::getCSRregister(uint32_t csr_address) {
    // The switch will switch on the csr_address and check the number. Despite the different number system. 
    // It will still work because the numbers are the same in decimal and hex. The switch will just check the number.
    switch (csr_address) {
        case 0xF14: 
            return mhartid;
        case 0x180: 
            return satp;

        // For these csr, we probably need to call/ensure it is updated to the current version
        // before returning it. So like time and timeh would make sense to call a func to get
        // the UNIX time before we return it.
        case 0xC00: 
            return cycle;
        case 0xC80: 
            return cycleh;

        // These two registers addresses deal with time therefore we have to get the current time
        // before returning it.
        case 0xC01: 
            updateTimeRegisters();
            return time;
        case 0xC81: 
            updateTimeRegisters();
            return timeh;
        case 0xC02: 
            return instret;
        case 0xC82: 
            return instreth;
        default:
            throw std::out_of_range("CSR address out of range");
    }
}


void Hart::setCSRregister(uint32_t csr_address, uint32_t value) {
    switch (csr_address) {
        case 0x180:
            if (mmu_enabled) {
                satp = value;
            }
            break;

        // These CSR regsiters are read only.
        case 0xF14: 
        case 0xC00: 
        case 0xC80: 
        case 0xC01: 
        case 0xC81: 
        case 0xC02:
        case 0xC82: 
            /* Writing to a read-only CSR will trigger an illegal instruction and park the HART. */
            throw std::runtime_error("Illegal Instruction: 0x" + std::to_string(csr_address));
            break;
        default:
            throw std::runtime_error("Invalid CSR Address: 0x" + std::to_string(csr_address));
    }
}

void Hart::incrementTickCycle() {
    // Increment the cycle counter by 1
    cycle++;
    // Check for overflow and increment the upper 32 bits if necessary
    if (cycle == 0) {
        cycleh++;
    }
}

// This function keeps track of the number of instructions executed successfully by the hart. 
// It increments the instret register by 1 each time an instruction is executed.
void Hart::incrementInstret() {
    // Increment the instret counter by 1
    instret++;
    // Check for overflow and increment the upper 32 bits if necessary
    if (instret == 0) {
        instreth++;
    }
}

void Hart::updateTimeRegisters() {
    // Need to initalize the time and timeh register to the time since the UNIX epoch time in seconds.
    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    auto total_seconds = std::chrono::duration_cast<std::chrono::seconds>(duration).count();

    // when downcasting to uint32_t, it will take the lower 32 bits. therefore it will take the lower 32 bits of total_seconds.
    time = static_cast<uint32_t>(total_seconds); 

    // right shift the most significant 32 bits to be the new lower 32 bits. This way it will be preserved when downcasting to uint32_t.
    timeh = static_cast<uint32_t>((total_seconds >> 32)); 
}