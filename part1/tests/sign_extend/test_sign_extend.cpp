//g++ -std=c++23 -Wall -Wextra -I. test_sign_extend.cpp -o test_sign_extend
// ./test_sign_extend

#include <iostream>
#include <cassert>
#include <cstdint>
#include "sign_extend.hpp"

void test_positive_values() {
    // 12-bit max positive (+2047) -> bit 11 is 0
    assert(signExtend(0x000007FFu, 11) == 0x000007FFu);

    // 8-bit positive (+127) -> bit 7 is 0
    assert(signExtend(0x0000007Fu, 7) == 0x0000007Fu);

    // Zero
    assert(signExtend(0x00000000u, 11) == 0x00000000u);

    std::cout << "[PASS] Positive values\n";
}

void test_negative_values() {
    // 12-bit minimum negative (-2048) -> bit 11 is 1
    assert(signExtend(0x00000800u, 11) == 0xFFFFF800u);

    // 12-bit -1 -> bit 11 is 1
    assert(signExtend(0x00000FFFu, 11) == 0xFFFFFFFFu);

    // 8-bit -128 (0x80) -> bit 7 is 1
    assert(signExtend(0x00000080u, 7) == 0xFFFFFF80u);

    // 16-bit -32768 (0x8000) -> bit 15 is 1
    assert(signExtend(0x00008000u, 15) == 0xFFFF8000u);

    std::cout << "[PASS] Negative values\n";
}

void test_dirty_bits_sanitization() {
    // Positive payload (0x5) with upper garbage (0xABCD...) and bit 11 = 0
    assert(signExtend(0xABCD0005u, 11) == 0x00000005u);

    // Negative payload (0x800) with upper garbage (0xABCD...) and bit 11 = 1
    assert(signExtend(0xABCD0800u, 11) == 0xFFFFF800u);

    // 8-bit LB load with opcode/register garbage in upper bits
    assert(signExtend(0xFE12347Fu, 7) == 0x0000007Fu);  // Positive payload
    assert(signExtend(0xFE123480u, 7) == 0xFFFFFF80u);  // Negative payload

    std::cout << "[PASS] Dirty bits sanitization\n";
}

void test_boundary_positions() {
    // 1-bit value: 0 -> 0x00000000
    assert(signExtend(0x00000000u, 0) == 0x00000000u);

    // 1-bit value: 1 -> 0xFFFFFFFF (-1)
    assert(signExtend(0x00000001u, 0) == 0xFFFFFFFFu);

    // 31st-bit (Full 32-bit identity checks)
    assert(signExtend(0x7FFFFFFFu, 31) == 0x7FFFFFFFu);
    assert(signExtend(0x80000000u, 31) == 0x80000000u);

    // 20-bit RISC-V J-type immediate (bit 19 is sign bit)
    assert(signExtend(0x00080000u, 19) == 0xFFF80000u);

    std::cout << "[PASS] Boundary bit positions\n";
}

int main() {
    test_positive_values();
    test_negative_values();
    test_dirty_bits_sanitization();
    test_boundary_positions();

    std::cout << "\nAll sign_extend assertions passed successfully!\n";
    return 0;
}