#ifndef CONFIG_HPP
#define CONFIG_HPP

#include <cstdint>
#include <string>

struct Config {
    std::string file = "";              // Placeholder for configuration identifier; the -f flag
    std::string elf_file = "";          // Placeholder for ELF file path; the -i flag
    std::string output_file = "";       // Placeholder for output file path; the -o flag
    
    bool m = true;                      // State of the RV32M extension
    bool a = true;                      // State of the RV32A extension

    uint32_t mem = 1048576;              // RAM size in bytes
    uint32_t harts = 4;                  // Number of cores
    uint32_t cycleFrequency = 100;       // Cycle frequency in Hz

    uint32_t cacheLevels = 3;            // Number of cache levels

    /* Cache configuration 
    * dm = direct-mapped, 
    * sa,<ways exponent> = set-associative,
    * fa = fully-associative. 
    * Exponent is the number of ways as an exponent to 2. Example (3 = 2^3 = 8 ways)
    */
    std::string c1 = "dm";              // L1 cache is direct-mapped
    std::string c2 = "sa,3";            // L2 cache is set-associative with 2^3=8 ways
    std::string c3 = "fa";              // L3 cache is fully-associative

    /* Cache Size */
    uint32_t cS1 = 1024;                    // L1 cache is 1KB
    uint32_t cS2 = 2048;                    // L2 cache is 2KB
    uint32_t cS3 = 4096;                    // L3 cache is 4KB

    /* Cache block size as a power of two (2^4=16B */
    uint32_t cB1 = 4;                    // Block size of L1 = 2^4 = 16 bytes
    uint32_t cB2 = 5;                    // Block size of L2 = 2^5 = 32 bytes
    uint32_t cB3 = 6;                    // Block size of L3 = 2^6 = 64 bytes

    /* Cache write policy and eviction policy */
    std::string cW1 = "wt";        // L1 cache write policy (wb = write-back or wt = write-through)
    std::string cW2 = "wt";        // L2 cache write policy (wb = write-back or wt = write-through)
    std::string cW3 = "wb";        // L3 cache write policy (wb = write-back or wt = write-through)
    std::string cE1 = "fifo";      // L1 eviction policy (fifo = FIFO, lru = LRU, lfu = LFU)
    std::string cE2 = "lru";       // L2 eviction policy (fifo = FIFO, lru = LRU, lfu = LFU)
    std::string cE3 = "lfu";       // L3 eviction policy (fifo = FIFO, lru = LRU, lfu = LFU)

    /* Specifies the cache coherency protocol. 
    Can be none, snoop, or dir for no coherency, snooping coherency, and directory-based coherency, 
    respectively. The MESI protocol will be used.*/
    std::string cC = "snoop";         // cache coherency

    uint32_t bp = 64;          // Number of rows in the branch predictor table. 0 disables branch prediction.
    uint32_t bpD = 0;          // Default prediction if branch address is not in the table. Can be 0 (strongly not taken), 1, 2, or 3 (strongly taken)
    std::string mmu = "on";   // MMU state (on = can be turned on via satp register, off = satp register hardwired to 0)
    uint32_t tlb = 8;          // Number of TLB slots. 0 disables the TLB.
    std::string tlbE = "lru"; // The eviction policy of the TLB (fifo = first-in, first-out, lfu = least-frequently used, or lru = least-recently used) 
};

// actual function to parse the command and update the config struct.
Config parseConfig(int argc, char** argv);

// dump config
void printConfig(const Config& config);

#endif 