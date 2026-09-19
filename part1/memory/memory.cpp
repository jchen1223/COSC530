#include "memory.hpp"
#include <stdexcept>

using namespace std;

Memory::Memory(uint64_t size) : mem(new uint8_t[size]), memSize(size) {
    // deliberately nothing else here -- no fill, no memset, no loop.
    // `new uint8_t[size]` with no parentheses leaves contents genuinely indeterminate.
}

uint64_t Memory::size() const {
    return memSize;
}

uint8_t Memory::readByte(uint32_t address) const {
    if (address >= memSize) {
        throw std::out_of_range("Read out of bounds");
    }
    return mem[address];
}

void Memory::writeByte(uint32_t address, uint8_t value) {
    if (address >= memSize) {
        throw std::out_of_range("Write out of bounds");
    }
    mem[address] = value;
}