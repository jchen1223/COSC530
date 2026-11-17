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

// make sure everything is in bounds.
// we use uint64_t to avoid overflow when adding address and width.
bool Memory::inBounds(uint32_t address, uint32_t width) const {
    return static_cast<uint64_t>(address) + static_cast<uint64_t>(width) <= static_cast<uint64_t>(memSize);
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

uint32_t Memory::readLE(uint32_t address, uint32_t width) const {
    std::lock_guard<std::mutex> lock(mtx);
    if (!inBounds(address, width)) {
        throw std::out_of_range("Read out of bounds");
    }
    uint32_t val = 0;
    for (uint32_t i = 0; i < width; ++i) {
        val |= static_cast<uint32_t>(mem[address + i]) << (8 * i);
    }
    return val;
}

void Memory::writeLE(uint32_t address, uint32_t width, uint32_t value) {
    std::lock_guard<std::mutex> lock(mtx);
    if (!inBounds(address, width)) {
        throw std::out_of_range("Write out of bounds");
    }
    for (uint32_t i = 0; i < width; ++i) {
        mem[address + i] = static_cast<uint8_t>((value >> (8 * i)) & 0xFFu);
    }
}

void Memory::readBlock(uint32_t address, uint8_t* dst, uint32_t size) const {
    std::lock_guard<std::mutex> lock(mtx);
    if (!inBounds(address, size)) {
        throw std::out_of_range("Block read out of bounds");
    }
    for (uint32_t i = 0; i < size; ++i) {
        dst[i] = mem[address + i];
    }
}

void Memory::writeBlock(uint32_t address, const uint8_t* src, uint32_t size) {
    std::lock_guard<std::mutex> lock(mtx);
    if (!inBounds(address, size)) {
        throw std::out_of_range("Block write out of bounds");
    }
    for (uint32_t i = 0; i < size; ++i) {
        mem[address + i] = src[i];
    }
}

uint32_t Memory::atomicRMW(uint32_t address, uint32_t rs2Val, AmoOp op) {
    std::lock_guard<std::mutex> lock(mtx);
    if (!inBounds(address, 4)) {
        throw std::out_of_range("AMO out of bounds");
    }

    // read existing 32-bit little-endian word
    uint32_t oldVal = static_cast<uint32_t>(mem[address])
                    | (static_cast<uint32_t>(mem[address + 1]) << 8)
                    | (static_cast<uint32_t>(mem[address + 2]) << 16)
                    | (static_cast<uint32_t>(mem[address + 3]) << 24);

    // compute updated value
    uint32_t newVal = oldVal;
    switch (op) {
        case AmoOp::Add:  
            newVal = oldVal + rs2Val; 
            break;
        case AmoOp::Swap: 
            newVal = rs2Val; 
            break;
        case AmoOp::Xor:  
            newVal = oldVal ^ rs2Val; 
            break;
        case AmoOp::Or:   newVal = oldVal | rs2Val; 
            break;
        case AmoOp::And:  newVal = oldVal & rs2Val; 
            break;
        case AmoOp::Min:  newVal = (static_cast<int32_t>(oldVal) < static_cast<int32_t>(rs2Val)) ? oldVal : rs2Val; 
            break;
        case AmoOp::Max:  newVal = (static_cast<int32_t>(oldVal) > static_cast<int32_t>(rs2Val)) ? oldVal : rs2Val; 
            break;
        case AmoOp::MinU: newVal = (oldVal < rs2Val) ? oldVal : rs2Val; 
            break;
        case AmoOp::MaxU: newVal = (oldVal > rs2Val) ? oldVal : rs2Val; 
            break;
    }

    // write the updated 32-bit little-endian word back while still holding mtx
    mem[address] = static_cast<uint8_t>(newVal & 0xFFu);
    mem[address + 1] = static_cast<uint8_t>((newVal >> 8) & 0xFFu);
    mem[address + 2] = static_cast<uint8_t>((newVal >> 16) & 0xFFu);
    mem[address + 3] = static_cast<uint8_t>((newVal >> 24) & 0xFFu);

    // have to return the old value.
    return oldVal;
}