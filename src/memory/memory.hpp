#ifndef MEMORY_HPP
#define MEMORY_HPP

#include <memory>
#include <string>
#include <cstdint>
#include <mutex>

// make a enum class for the atomic read-modify-write operations.
enum class AmoOp : uint8_t {
    Add, 
    Swap, 
    Xor, 
    Or, 
    And, 
    Min, 
    Max, 
    MinU, 
    MaxU
};

class Memory {
    private:
        // reason for using smart pointer is to ensure that the memory is automatically deallocated when the Memory object is 
        // destroyed, preventing memory leaks.
        // also because it is like a dynamic array. we would use a vector but it would zero fill the memory which isn't allowed.
        // uses uint8_t because each addressable unit in memory is a byte, and uint8_t is an unsigned integer type that is exactly 
        // 8 bits (1 byte) wide.
        std::unique_ptr<uint8_t[]> mem;
        uint32_t memSize;

        // mutable so the const readLE/readBlock can lock it
        mutable std::mutex mtx;   

    public:
        explicit Memory(uint32_t size);


        bool inBounds(uint32_t address, uint32_t width) const;
        uint8_t readByte(uint32_t address) const;
        void writeByte(uint32_t address, uint8_t value);

        // Thread-safe little-endian multi-byte helpers (width = 1, 2, or 4 bytes so we can handle byte, halfword, and word accesses)
        uint32_t readLE(uint32_t address, uint32_t width) const;
        void writeLE(uint32_t address, uint32_t width, uint32_t value);

        // Thread-safe block transfers for cache line fills and writebacks
        void readBlock(uint32_t address, uint8_t* dst, uint32_t size) const;
        void writeBlock(uint32_t address, const uint8_t* src, uint32_t size);

        uint32_t atomicRMW(uint32_t address, uint32_t rs2Val, AmoOp op);

        uint32_t size() const;

        void dumpToFile(const std::string& filename);

};


#endif 