#ifndef MEMSYS_HPP
#define MEMSYS_HPP

#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>
#include "../config/config.hpp"
#include "../memory/memory.hpp"
#include "../registers/registers.hpp"
#include "cache.hpp"
#include "mmu.hpp"

/* tldr summary and notes:
 * 
 * memstage calls memsystem which tranverses l1 to l2 to l3 to memory.
 * 
 * every load and store from every HART goes through MemSystem so MemStage never touches caches or RAM directly. 
 * MemSystem owns each HART's private L1 and L2 caches, the single shared L3 cache, the per-HART LR/SC reservation table, and
 * the coherency logic.
 *
 * each cache level lookup that misses adds one stall cycle, so an L1 hit costs
 * zero extra cycles while missing all the way to RAM costs up to three cycles.
 * memsystem reports the total miss count through the misses out-parameter so
 * mematage can stall the pipeline accordingly.
 *
 * coherency prevents HARTs from reading stale data by tracking MESI states on private L1 and L2 lines. 
 * snoop mode broadcasts transactions across the serialized bus lock, dir mode maintains a
 * group of sharers so only potential holders are contacted, and none disables coherency entirely.
 *
 * write-back levels always use write-allocate, bringing the block in on a write miss and marking it dirty 
 * until eviction, whereas write-through levels use no-write-allocate, bypassing the cache on misses and 
 * updating the next level down on hits. Instruction fetches bypass the data caches and read RAM
 * directly, so code written into a write-back cache will not be seen by fetch.
 *
 * threads must always acquire locks in strict outer-to-inner order, e.g. the MMU lock,
 * then reservation lock, then bus lock, then RAM lock, so that two threads can never deadlock waiting on each other.
 */

// memsystem is the memory seam so basically the single door every data access goes through.
// memstage accesses memsystem which then accesses l1 to l2 to l3 to memory or ram.
// memsystem inherits pagetablereader, which is the small interface the mmu uses to read page table entries.
// that way the mmu can read a pte through the caches without knowing anything about how the caches work.
class MemSystem : public PageTableReader {
    private:
        // the real ram. the caches hold copies of pieces of this.
        Memory& memory;

        // how many cache levels exist (0..3), straight from -cL
        uint32_t cacheLevels;

        // l1 and l2 hold one cache per HART (index = hart id). l3 is shared by every HART.
        // unique_ptr because Cache is big and we never want to copy a cache by accident.
        std::vector<std::unique_ptr<Cache>> l1;
        std::vector<std::unique_ptr<Cache>> l2;
        std::unique_ptr<Cache> l3;

        // one lr reservation per HART: the physical word address that LR.W reserved.
        // lr.w marks an address, and a later sc.w to that same address only succeeds if nobody else
        // wrote to it in between. valid = false means this hart holds no reservation right now.
        struct Reservation {
            bool valid = false;
            uint32_t addr = 0;
        };
        std::vector<Reservation> reservations;

        // guards the reservation table. it holds it across the check reservation + write + invalidate so that a
        // SC.W and a conflicting store from another HART can never interleave.
        // without this, hart 1 could slip a store in between hart 0 checking its reservation and hart 0
        // writing, and the sc.w would succeed even though it should have failed.
        std::mutex resMutex;

        // the bus.
        // every hart that does a cache access holds it, so that there can be only one cache tranversal at a time.
        // this also protects l1, l2, l3 and the directory because they are all only touched while holding it.
        std::mutex busMutex;

        // how many harts exist. used to size the per-hart vectors and to loop over the other harts.
        uint32_t numHarts;

        // which of the three coherency modes -cC picked
        enum class Coherence : uint8_t {
            None,
            Snoop,
            Directory
        };
        Coherence coherence;

        // directory: granule number is the bitmask of HARTs that may hold a line covering that granule.
        // a granule is the smallest private block size, so every line covers whole granules.
        // example: if the smallest private block is 16 bytes then granuleBits = 4 and the address 0x123
        // is in granule 0x123 >> 4 = 0x12. bit h of directory[0x12] is set if hart h might hold that granule.
        uint32_t granuleBits = 0;
        std::unordered_map<uint32_t, uint32_t> directory;

        // gives back the cache for one hart and one level. level 1 and 2 are looked up by hartId, level 3
        // ignores hartId because it is shared. gives back nullptr if that level does not exist.
        Cache* cacheAt(uint32_t hartId, uint32_t level) const;

        // coherency only matters when there is more than one HART with private caches.
        // with one hart there is nobody to disagree with and with no cache there is nothing to be stale.
        bool coherent() const { return coherence != Coherence::None && cacheLevels >= 1 && numHarts > 1; }

        // harts a transaction on [addr, addr + len) has to visit (all others for snoop, sharers for dir).
        std::vector<uint32_t> targets(uint32_t requester, uint32_t addr, uint32_t len);
        // directory bookkeeping: remember that hartId may now hold [addr, addr + len).
        void dirAdd(uint32_t hartId, uint32_t addr, uint32_t len);

        // writes bytes into the levels below fromLevel without allocating in private caches.
        // used when a dirty line is being cleaned: the bytes must land in a lower level that already
        // has the line (or in ram) but we do not want to create a brand new line in a private cache.
        void pushDown(uint32_t hartId, uint32_t level, uint32_t addr, const uint8_t* in, uint32_t len);

        // writes every dirty private line of hartId that overlaps the range down to the shared level.
        void writeBackPrivate(uint32_t hartId, uint32_t addr, uint32_t len);

        // BusRd: other HARTs write back dirty copies and demote to shared. true if any other copy exists.
        // this is what a read miss sends out so that nobody keeps a modified copy that is newer than the
        // data the requester is about to read from below.
        bool snoopRead(uint32_t requester, uint32_t addr, uint32_t len);

        // BusRdX / upgrade: other HARTs write back dirty copies and invalidate them.
        // this is what a write sends out when the writer does not already own the line exclusively.
        void snoopInvalidate(uint32_t requester, uint32_t addr, uint32_t len);

        // true if hartId already holds the range exclusively (every overlapping line is M or E).
        // if so the write can skip the bus completely (this is the silent e -> m upgrade).
        bool ownsExclusively(uint32_t hartId, uint32_t addr, uint32_t len);

        // after a store: every private line of hartId that overlaps the range becomes Modified.
        void markModified(uint32_t hartId, uint32_t addr, uint32_t len);

        // RAM access that tolerates blocks hanging off the end of RAM (reads give 0, writes are dropped there).
        // this happens when the ram size is not a multiple of a cache block size.
        void ramRead(uint32_t addr, uint8_t* out, uint32_t len);
        void ramWrite(uint32_t addr, const uint8_t* in, uint32_t len);

        // hierarchy walk. level is 1..3; a level above cacheLevels means RAM. misses is incremented for
        // every failed tag lookup. The caller must hold busMutex.
        // these call each other recursively: a miss in level n calls the same function for level n + 1,
        // and the recursion ends when the level number goes past the last cache, which means ram.
        void readLevel(uint32_t hartId, uint32_t level, uint32_t addr, uint8_t* out, uint32_t len, uint32_t& misses);
        void writeLevel(uint32_t hartId, uint32_t level, uint32_t addr, const uint8_t* in, uint32_t len, uint32_t& misses);

        // brings the block at base into cache c (reading it from the level below) and writes a dirty victim down.
        CacheLine& fillFromBelow(uint32_t hartId, uint32_t level, Cache& c, uint32_t base, uint32_t& misses);

        // writes back and drops every cached copy (all HARTs, all levels) of [paddr, paddr + len).
        // caller must hold busMutex.
        // used by amo, because an amo is done at ram and no cache may keep its own version of that word.
        void flushInvalidate(uint32_t paddr, uint32_t len);

        // clears every reservation that overlaps [paddr, paddr + width). Caller must hold resMutex.
        void invalidateReservations(uint32_t paddr, uint32_t width);

        // unlocked bodies shared by the public calls (caller holds the locks)
        // they exist so that sc.w and lr.w can reuse the read/write code while already holding the locks.
        // (std::mutex is not recursive, so calling the public read() from inside a locked section would deadlock.)
        uint32_t readLocked(uint32_t hartId, uint32_t paddr, uint32_t width, uint32_t& misses);
        void writeLocked(uint32_t hartId, uint32_t paddr, uint32_t width, uint32_t value, uint32_t& misses);

    public:
        // builds the caches from the configuration. Throws std::runtime_error on an invalid cache setup.
        MemSystem(Memory& m, const Config& config);

        // reads a page-table entry through this HART's caches (used by the MMU's page-table walker).
        // going through the caches means the walker also sees page table writes that have not reached ram yet.
        bool readPte(uint32_t hartId, uint64_t paddr, uint32_t& pte, uint32_t& misses) override;

        // virtual address to physical address via the HART's MMU, then the RAM bounds check. 
        // if it returns false then it fills fault with the ParkReason that matches the access type (load/store page/access fault).
        // misses is incremented by the stall cost of the translation (TLB miss + page-walk cache misses).
        bool translate(Mmu& mmu, uint32_t vaddr, uint32_t width, AccessType type,
                       uint32_t& paddr, ParkReason& fault, uint32_t& misses);

        // plain data access. width is 1, 2 or 4 bytes (any alignment). paddr must have passed translate().
        uint32_t read(uint32_t hartId, uint32_t paddr, uint32_t width, uint32_t& misses);
        // A store also invalidates any LR reservation that overlaps it (on every HART).
        void write(uint32_t hartId, uint32_t paddr, uint32_t width, uint32_t value, uint32_t& misses);

        // atomic read-modify-write (AMO*.W). Flushes every cached copy of the word first, then does the
        // RMW on RAM under one lock. Returns the old value.
        uint32_t amo(uint32_t hartId, uint32_t paddr, uint32_t operand, AmoOp op, uint32_t& misses);

        // LR.W: read the word and reserve its address for this HART.
        uint32_t loadReserved(uint32_t hartId, uint32_t paddr, uint32_t& misses);
        // SC.W: store only if this HART still holds the reservation for paddr. Returns true on success
        // (rd gets 0) or false on failure (rd gets 1). Either way the reservation is consumed.
        bool storeConditional(uint32_t hartId, uint32_t paddr, uint32_t value, uint32_t& misses);

        // writes every dirty line down to RAM (used before reading final memory contents).
        // a write-back cache can hold data that ram does not have yet, so anything that wants to look at
        // ram directly (a memory dump, a test) has to call this first.
        void flushAll();

        // read-only access to a cache level for statistics and tests; nullptr if the level does not exist.
        const Cache* cache(uint32_t hartId, uint32_t level) const { return cacheAt(hartId, level); }
        uint32_t levels() const { return cacheLevels; }

        // coherency counters
        struct CoherenceStats {
            uint64_t busReads = 0;        // read-miss transactions that had to look at other HARTs
            uint64_t busInvalidates = 0;  // write transactions that invalidated other HARTs' copies
            uint64_t writebacks = 0;      // dirty lines written down because of a snoop
            uint64_t invalidations = 0;   // lines invalidated in other HARTs
            uint64_t dirLookups = 0;      // directory consultations (dir mode only)
            uint64_t snoopsSent = 0;      // HARTs contacted by transactions (snoop: all others, dir: sharers only)
        };
        const CoherenceStats& coherenceStats() const { return stats; }

    private:
        // declared after the struct above so the struct is a complete type here
        CoherenceStats stats;
};

#endif