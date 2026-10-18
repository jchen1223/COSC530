#ifndef MEMORY_HPP
#define MEMORY_HPP

#include <memory>
#include <string>
#include <cstdint>

class Memory {
    private:
        // reason for using smart pointer is to ensure that the memory is automatically deallocated when the Memory object is 
        // destroyed, preventing memory leaks.
        // also because it is like a dynamic array. we would use a vector but it would zero fill the memory which isn't allowed.
        // uses uint8_t because each addressable unit in memory is a byte, and uint8_t is an unsigned integer type that is exactly 
        // 8 bits (1 byte) wide.
        std::unique_ptr<uint8_t[]> mem;
        uint32_t memSize;

    public:
        explicit Memory(uint32_t size);

        uint8_t readByte(uint32_t address) const;
        void writeByte(uint32_t address, uint8_t value);

        uint32_t size() const;

        void dumpToFile(const std::string& filename);

};


#endif 