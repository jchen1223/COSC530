// g++ -Wall -Wextra -std=c++17 test_registers.cpp registers.cpp -o test_regs && ./test_regs

// g++ -Wall -Wextra -std=c++17 -I. tests/test_registers.cpp registers.cpp -o tests/test_regs && ./tests/test_regs

#include <registers.hpp>
#include <iostream>
#include <cassert>
#include <stdexcept>

int main() {
    Registers regs;

    // Test 1: All 32 registers are initialized to 0
    for (uint32_t i = 0; i < 32; ++i) {
        assert(regs.read(i) == 0 && "Error: Register not zero-initialized!");
    }
    std::cout << "[PASS] Initialization Test: All 32 registers initialized to 0\n";

    // Test 2: Standard write and read across normal registers (x1 and x31)
    regs.write(1, 0x12345678);
    assert(regs.read(1) == 0x12345678 && "Error: Read back incorrect value from x1!");
    
    regs.write(31, 0xFFFFFFFF);
    assert(regs.read(31) == 0xFFFFFFFF && "Error: Read back incorrect value from x31!");
    std::cout << "[PASS] Standard Read/Write Test\n";

    // Test 3: Hardwired x0 protection (writes to x0 must be silently ignored)
    regs.write(0, 0xDEADBEEF);
    assert(regs.read(0) == 0 && "Error: x0 was modified! Must remain hardwired to 0.");
    std::cout << "[PASS] Hardwired x0 Protection Test\n";

    // Test 4: Out-of-bounds read and write exception handling
    bool caught_out_of_bounds_read = false;
    try {
        regs.read(32);
    } catch (const std::out_of_range&) {
        caught_out_of_bounds_read = true;
    }
    assert(caught_out_of_bounds_read && "Error: Failed to catch out-of-bounds read exception!");

    bool caught_out_of_bounds_write = false;
    try {
        regs.write(35, 0x100);
    } catch (const std::out_of_range&) {
        caught_out_of_bounds_write = true;
    }
    assert(caught_out_of_bounds_write && "Error: Failed to catch out-of-bounds write exception!");
    std::cout << "[PASS] Out-of-Bounds Exception Test\n";

    // Test 5: Register dump output inspection
    std::cout << "\n--- Register File Dump ---\n";
    regs.dumpArray();

    std::cout << "\nAll register tests passed successfully!\n";
    return 0;
}