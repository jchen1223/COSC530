#ifndef CACHE_HPP
#define CACHE_HPP

#include <cstdint>
#include <string>
#include <vector>

// how a block address maps onto the cache.
enum class CacheAssoc : uint8_t {
    DirectMapped,
    SetAssociative,
    FullyAssociative
};

// which line of a full set is thrown out on a miss.
enum class EvictPolicy : uint8_t {
    Fifo,
    Lru,
    Lfu
};

// MESI coherency state of a line. 
// only the private caches, so l1 and l2, take part while l3 is the shared level.
enum class Mesi : uint8_t {
    Invalid,
    Shared,      // clean, other caches may hold a copy
    Exclusive,   // clean, no other cache holds a copy
    Modified     // this cache owns the line and may hold newer data than the levels below
};

// One cache line. The line holds its own copy of the bytes, so a write-back cache really can hold
// data that RAM does not have yet.
struct CacheLine {
    bool valid = false;
    bool dirty = false;
    Mesi state = Mesi::Invalid;
    uint32_t tag = 0;

    // bookkeeping for the three eviction policies
    uint64_t insertOrder = 0;   // fifo: when the line was filled
    uint64_t lastUse = 0;       // lru: when the line was last hit (or filled)
    uint64_t useCount = 0;      // lfu: how many times the line was used
    std::vector<uint8_t> data;
};

// what fill() throws out. 
// if the dirty bit is true then the caller must write data down to the next level.
// reminder that dirty bit being it is modified.
struct Eviction {
    bool dirty = false;
    uint32_t addr = 0;
    std::vector<uint8_t> data;
};

// one level of cache (an L1, an L2 or the shared L3). the class should only know about its own lines.
// walking the hierarchy so anything involving misses, write-through, write-back is memsystem's job.
class Cache {
    private:
        std::string name;
        CacheAssoc assoc;
        EvictPolicy policy;
        bool writeBackPolicy;
        uint32_t blockBytes;
        uint32_t blockBits;
        uint32_t numSets;
        uint32_t numWays;

        // set s owns lines[s * numWays] .. lines[s * numWays + numWays - 1]
        std::vector<CacheLine> lines;

        // monotonically increasing counter used as the "time" for FIFO and LRU
        uint64_t clock = 0;
        uint64_t hitCount = 0;
        uint64_t missCount = 0;

        uint32_t setIndex(uint32_t paddr) const;
        uint32_t tagOf(uint32_t paddr) const;

    public:
        // type: "dm", "fa" or "sa,<ways exponent>". 
        // write: "wt" or "wb". evict: "fifo", "lru" or "lfu".
        Cache(const std::string& levelName, const std::string& type, uint32_t sizeBytes,
              uint32_t blockExp, const std::string& write, const std::string& evict);

        // return information
        uint32_t blockSize() const { return blockBytes; }
        bool isWriteBack() const { return writeBackPolicy; }
        uint32_t sets() const { return numSets; }
        uint32_t ways() const { return numWays; }
        uint64_t hits() const { return hitCount; }
        uint64_t misses() const { return missCount; }
        const std::string& levelName() const { return name; }

        // address of the first byte of the block that contains paddr
        uint32_t blockBase(uint32_t paddr) const { return paddr & ~(blockBytes - 1); }

        // finds the valid line holding paddr, or nullptr. counts a hit or a miss.
        CacheLine* lookup(uint32_t paddr);

        // like lookup() function but changes nothing and counts nothing. 
        // we need this function for snoops.
        CacheLine* peek(uint32_t paddr);
        const CacheLine* peek(uint32_t paddr) const;

        // collects every valid line that holds at least one byte of [paddr, paddr + len).
        void findOverlapping(uint32_t paddr, uint32_t len, std::vector<CacheLine*>& found);

        // hit bookkeeping
        // it also refreshes the lru time and increments the lfu counter.
        void touch(CacheLine& line);

        // installs a block (blockBytes bytes at block) after choosing a victim with the eviction policy.
        // an invalid way is always used first. returns the new line. evicted describes the victim.
        CacheLine& fill(uint32_t paddr, const uint8_t* block, Eviction& evicted);

        // address of the first byte of the block a line holds
        uint32_t lineBase(const CacheLine& line) const;

        // direct access to every line, used for flushing.
        std::vector<CacheLine>& allLines() { return lines; }
};

#endif