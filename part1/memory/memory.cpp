/*
* Jeffrey Chen
* 9/20/2026
* Define the functions for the memory class.
*/

#include "memory.hpp"
#include <stdexcept>

using namespace std;

Memory::Memory(uint64_t size) : mem(new uint8_t[size]), memSize(size) {
    // deliberately have nothing here since it is handled in the initialization.
    // `new uint8_t[size]` with no parentheses leaves contents indeterminate and not pre populated.

    // This is basically the same thing but more expensive technically since it has to be copied and then assigned.
    // Therefore I commented this version out despite them doing the same.
    /* 
    mem = new uint8_t[size];
    memSize = size;
    */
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