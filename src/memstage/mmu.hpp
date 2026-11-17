#ifndef MMU_HPP
#define MMU_HPP

#include <cstdint>
#include <mutex>
#include <vector>
#include "../config/config.hpp"
#include "../memory/memory.hpp"
#include "../registers/registers.hpp"

// what the access is for. 
// the MMU needs it to pick the right permission bit so x, r, or w
// and the right fault instruction, load or store/amo fault.
enum class AccessType : uint8_t { 
    Fetch, 
    Load, 
    Store 
};

enum class MmuStatus : uint8_t {
    Ok,

    // invalid PTE, no leaf by level 0, or the R/W/X permission is missing
    PageFault,    

    // a page table or the final physical address lies outside RAM
    AccessFault   
};

// Where the page-table walker reads PTEs from. MemSystem implements this so that PTE reads go through
// the data caches. That matters: page tables are built by ordinary stores, and a write-back cache may hold
// those stores before RAM does.
class PageTableReader {
    public:
        virtual ~PageTableReader() = default;
        // Reads the 4-byte PTE at physical address paddr. Returns false if it lies outside RAM.
        // misses is incremented for every cache level that missed.
        virtual bool readPte(uint32_t hartId, uint64_t paddr, uint32_t& pte, uint32_t& misses) = 0;
};

// One TLB row. one page numbers are stored.
// level 1 is 4 megapage
// vpn = VPN[1] (10 bits), ppn = PPN[1] (12 bits)

// level 0 is 4 kilobyte page
// vpn = VPN[1:0] (20 bits), ppn = PPN[1:0] (22 bits)
struct TlbEntry {
    bool valid = false;
    uint32_t vpn = 0;
    uint32_t ppn = 0;
    uint8_t level = 0;
    bool r = false;
    bool w = false;
    bool x = false;
    bool u = false;
    bool g = false;
    bool a = false;
    bool d = false;

    // eviction bookkeeping 
    // fifo, lur, or lfu
    uint64_t insertOrder = 0;
    uint64_t lastUse = 0;
    uint64_t useCount = 0;
};

// there is one mmu per hart. 
// this is the struct that makes it so that the virtual addresses become physical addressess
// fetch and the memory stage both use it. 
// the satp is checked first. if the mode is 0 or bare or -mmu is off then we bypass translation.
class Mmu {
    private:
        Hart& hart;
        Memory& memory;
        PageTableReader* reader = nullptr;
        uint32_t hartId;

        std::vector<TlbEntry> tlb;
        uint32_t slots;

        // 0 = fifo, 1 = lru, 2 = lfu
        uint8_t policy;
        uint64_t clock = 0;
        uint64_t hitCount = 0;
        uint64_t missCount = 0;

        // the satp value the tlb contents belong to. a different value flushes the tlb.
        uint32_t lastSatp = 0;

        // fetch and the memory stage of one hart both use translate(), so the tlb needs a lock.
        // this lock is taken before the bus lock.
        std::mutex mtx;

        void flushAll();
        TlbEntry* findEntry(uint32_t vaddr);
        void insertEntry(const TlbEntry& entry);
        bool readPte(uint64_t paddr, uint32_t& pte, uint32_t& cycles);

        // checks permissions and builds the physical address from a leaf (shared by TLB hits and walks).
        MmuStatus finish(const TlbEntry& e, uint32_t vaddr, AccessType type, uint32_t& paddr);

    public:
        Mmu(Hart& h, Memory& m, const Config& config);

        // lets the walker read PTEs through the caches. Without it the walker reads RAM directly.
        void attach(PageTableReader* r) { reader = r; }

        // translates the vaddr. 
        // if it is ok, then the paddr is the physical address after we do the memory bounds check on the final data
        // address is done by the caller. 
        // cycles is the stall cost. so 1 for a TLB miss plus the cache misses
        // of the PTE reads, and 0 for a TLB hit or when translation is off.
        MmuStatus translate(uint32_t vaddr, AccessType type, uint32_t& paddr, uint32_t& cycles);

        // SFENCE.VMA. 
        // if allAddresses = rs1 is x0 then we flush everything, otherwise only the page of vaddr.
        // it does nothing if the tlb is disabled.
        void sfenceVma(bool allAddresses, uint32_t vaddr);

        uint64_t tlbHits() const { return hitCount; }
        uint64_t tlbMisses() const { return missCount; }
        uint32_t tlbSlots() const { return slots; }
};

#endif