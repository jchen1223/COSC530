/*
* Jeffrey Chen
* 9/20/2026
* Define the functions for the memory class.
*/

#include "memory.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace std;

Memory::Memory(uint32_t size) : mem(new uint8_t[size]), memSize(size) {
    // deliberately have nothing here since it is handled in the initialization.
    // `new uint8_t[size]` with no parentheses leaves contents indeterminate and not pre populated.

    // This is basically the same thing but more expensive technically since it has to be copied and then assigned.
    // Therefore I commented this version out despite them doing the same.
    /* 
    mem = new uint8_t[size];
    memSize = size;
    */
}

uint32_t Memory::size() const {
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

void Memory::dumpToFile(const std::string& filename) {
    std::ofstream outFile(filename, std::ios::binary);
    if (!outFile.is_open()) {
        std::cout << "Failed to open output file: " << filename << std::endl;
        return;
    }

    for (size_t i = 0; i < memSize; i++) {
        // Read byte from memory
        uint8_t byte = readByte(i); 
        outFile.write(reinterpret_cast<char*>(&byte), 1);
    }

    outFile.close();
    std::cout << "Wrote " << memSize << " bytes to " << filename << std::endl;
}