#include "memsys.hpp"
#include <algorithm>
#include <cstring>
#include <stdexcept>

using namespace std;

// constructor to initialize everything.
// it reads the cache settings out of the config and builds one Cache object per level. 
// every setting is validated inside the Cache constructor, which
// throws a runtime_error for a bad value, so a bad config stops the vm before any instruction runs.
MemSystem::MemSystem(Memory& m, const Config& config)
    : memory(m), cacheLevels(config.cacheLevels), reservations(config.harts), numHarts(config.harts) {
    // -cC picks how the private caches of different harts are kept consistent
    if (config.cC == "none") {
        coherence = Coherence::None;
    } else if (config.cC == "snoop") {
        coherence = Coherence::Snoop;
    } else if (config.cC == "dir") {
        coherence = Coherence::Directory;
    } else {
        // just in case
        throw runtime_error("Cache coherency must be none, snoop or dir, got '" + config.cC + "'");
    }

    // l1 and l2 are private, so every hart gets its own copy. the vector index is the hart id.
    if (cacheLevels >= 1) {
        for (uint32_t h = 0; h < config.harts; h++) {
            // make a smart pointer to a Cache object that holds all the pointers to all the things.
            l1.push_back(make_unique<Cache>("L1", config.c1, config.cS1, config.cB1, config.cW1, config.cE1));
        }
    }
    if (cacheLevels >= 2) {
        for (uint32_t h = 0; h < config.harts; h++) {
            l2.push_back(make_unique<Cache>("L2", config.c2, config.cS2, config.cB2, config.cW2, config.cE2));
        }
    }
    // l3 is shared, so there is only one no matter how many harts there are
    if (cacheLevels >= 3) {
        l3 = make_unique<Cache>("L3", config.c3, config.cS3, config.cB3, config.cW3, config.cE3);
    }

    // directory granule is the smallest private block, so a line always covers whole granules.
    // i.e. it is the smallest chunk of memory tracked by a cache directory
    // to keep data synchronized across multiple processor cores
    // e.g. a directory granule looks at a small block of memory 
    // like variables or numbers and records which processor cores are holding a copy of it.

    // config.cB1 is the exponent (block size = 2^cB1 bytes) so it is also the number of low address bits
    // that are the offset inside a block. shifting an address right by that many bits gives its granule number.
    if (cacheLevels >= 1) {
        uint32_t smallest = config.cB1;
        if (cacheLevels >= 2) {
            smallest = min(smallest, config.cB2);
        }
        granuleBits = smallest;
    }
}

// level 1 and 2 are per hart, level 3 is shared, anything else does not exist.
Cache* MemSystem::cacheAt(uint32_t hartId, uint32_t level) const {
    if (level < 1 || level > cacheLevels) {
        return nullptr;
    }
    if (level == 1) {
        // use the .get() from the unique pointer.
        return l1[hartId].get();
    }
    if (level == 2) {
        return l2[hartId].get();
    }
    return l3.get();
}

// marks invalid every reservation whose word [r, r + 4) shares a byte with the write [paddr, paddr + width).
void MemSystem::invalidateReservations(uint32_t paddr, uint32_t width) {
    // two ranges overlap when each one starts before the other one ends.
    // need to use uint64_t for the ends so that an address near 0xFFFFFFFF does not wrap around to 0.

    uint64_t writeEnd = static_cast<uint64_t>(paddr) + width;
    for (Reservation& r : reservations) {
        if (r.valid && r.addr < writeEnd && paddr < static_cast<uint64_t>(r.addr) + 4) {
            r.valid = false;
        }
    }
}

// turns a virtual address into a physical address, or says which fault it caused.

// there are two ways it can fail and they are two different park reasons
// the page table says no so the entry is invalid, wrong permission, etc, aka a page fault.
// the address points somewhere that is not ram or the page table itself is outside ram aka an access fault.

// the stall cost of the translation (tlb miss and the page walk) is added to misses so that memstage
// stalls for it exactly like it stalls for a cache miss.
bool MemSystem::translate(Mmu& mmu, uint32_t vaddr, uint32_t width, AccessType type,
                          uint32_t& paddr, ParkReason& fault, uint32_t& misses) {
    bool isStore = (type == AccessType::Store);

    // we need to check the SATP / MMU first.
    // if the BARE mode and -mmu off then we can return the paddr == vaddr at no cost.
    uint32_t walkCycles = 0;
    MmuStatus status = mmu.translate(vaddr, type, paddr, walkCycles);

    // the park reason depends on what the instruction was trying to do, so a store gets the store version.
    if (status == MmuStatus::PageFault) {
        fault = isStore ? ParkReason::StorePageFault : ParkReason::LoadPageFault;
        return false;
    }
    if (status == MmuStatus::AccessFault) {
        fault = isStore ? ParkReason::StoreAccessFault : ParkReason::LoadAccessFault;
        return false;
    }

    // if we get a TLB miss or need to page-walk reads then we stage stall for them
    misses += walkCycles;

    // lastly also check if the physical address must lie inside RAM,
    // otherwise it is an access fault.
    // this check is on the physical address, so it also catches a perfectly valid mapping that
    // happens to point past the end of ram.
    if (!memory.inBounds(paddr, width)) {
        fault = isStore ? ParkReason::StoreAccessFault : ParkReason::LoadAccessFault;
        return false;
    }
    return true;
}

// the mmu reads the PTEs here, so it sees stores that are still sitting in a write-back cache.

// the os writes its page tables with normal stores. if those stores are still only in a write-back cache then
// reading ram directly would see an old page table. going through the caches avoids that.

// a page table pointer can be up to 34 bits in sv32 but ram addresses are 32 bits, so anything above
// 0xFFFFFFFF is outside ram and fails as an access fault in the mmu.
bool MemSystem::readPte(uint32_t hartId, uint64_t paddr, uint32_t& pte, uint32_t& misses) {
    if (paddr > 0xFFFFFFFFull || !memory.inBounds(static_cast<uint32_t>(paddr), 4)) {
        return false;
    }
    pte = read(hartId, static_cast<uint32_t>(paddr), 4, misses);
    return true;
}

// a cache block can hang over the end of RAM when the RAM size is not a multiple of the block size.
// the part past the end reads as zero and is ignored on a write.

// e.g. ram is 1000 bytes and the block size is 64. the last block starts at 960 and wants bytes up
// to 1023 but ram only has up to 999. the extra bytes are made up as zeros and never written back.
void MemSystem::ramRead(uint32_t addr, uint8_t* out, uint32_t len) {
    uint32_t avail = 0;
    if (addr < memory.size()) {
        avail = min(len, memory.size() - addr);
    }
    if (avail > 0) {
        memory.readBlock(addr, out, avail);
    }

    // whatever is left past the end of ram is filled with zeros
    fill(out + avail, out + len, 0);
}

void MemSystem::ramWrite(uint32_t addr, const uint8_t* in, uint32_t len) {
    uint32_t avail = 0;
    if (addr < memory.size()) {
        avail = min(len, memory.size() - addr);
    }
    if (avail > 0) {
        memory.writeBlock(addr, in, avail);
    }
}

// reads the block at base from the next level down, installs it in c, and writes a dirty victim down.
CacheLine& MemSystem::fillFromBelow(uint32_t hartId, uint32_t level, Cache& c, uint32_t base, uint32_t& misses) {

    // what happens on a miss
    // for private levels only, it tell the other harts we are about to read this block so any dirty copy is
    // written down first, otherwise we would read old data from below.
    // then it reads  the whole block from the level below. that can miss again and recurse, that way is one access
    // can miss in l1, l2 and l3 and finally land in ram.
    // then it put the block in this cache. c.fill picks which line to throw out via the eviction policy if the set is full.
    // if the thrown out line was dirty, its data is the only up to date copy so it has to be written down.

    uint32_t bs = c.blockSize();

    // l1 and l2 are private to a hart and carry mesi states. l3 is shared and has no mesi state.
    bool privateLevel = (level <= 2);

    // before reading the block from below, other HARTs must write their dirty copies down
    // so that the data below is current and drop from Exclusive/Modified to Shared.
    bool shared = false;
    if (privateLevel && coherent()) {
        shared = snoopRead(hartId, base, bs);
    }

    // note that the block size of the level below can be smaller than ours for example l1 has 64 byte blocks
    // and l2 has 16 byte blocks. readLevel handles that by reading the block one l2 sized piece at a time.
    vector<uint8_t> block(bs);
    readLevel(hartId, level + 1, base, block.data(), bs, misses);

    Eviction evicted;
    CacheLine& line = c.fill(base, block.data(), evicted);
    if (privateLevel) {
        // shared if another HART has a copy, otherwise Exclusive
        line.state = shared ? Mesi::Shared : Mesi::Exclusive;
        // in directory mode we also record that this hart now holds the block, so later transactions
        // on it know to contact this hart.
        if (coherence == Coherence::Directory && numHarts > 1) {
            dirAdd(hartId, base, bs);
        }
    }
    if (evicted.dirty) {
        // a write-back of a victim is not a demand lookup, so its misses are not charged to the access.
        
        uint32_t ignored = 0;
        writeLevel(hartId, level + 1, evicted.addr, evicted.data.data(), bs, ignored);
    }
    return line;
}

// reads len bytes at addr from this level. the range may cross block boundaries of this level, so it is
// handled one block-sized chunk at a time.
// for every chunk, if the block is in this cache (hit) we copy from it. if not (miss) we count one miss,
// bring the whole block in with fillFromBelow, and then copy from it.
void MemSystem::readLevel(uint32_t hartId, uint32_t level, uint32_t addr, uint8_t* out, uint32_t len, uint32_t& misses) {
    // past the last cache level there is only ram
    if (level > cacheLevels) {
        ramRead(addr, out, len);
        return;
    }
    Cache& c = *cacheAt(hartId, level);
    uint32_t bs = c.blockSize();
    while (len > 0) {
        // base = first byte of the block that holds addr. offset = where addr sits inside that block.
        // chunk = how many bytes we can take from this block before running into the next block.
        uint32_t base = c.blockBase(addr);
        uint32_t offset = addr - base;
        uint32_t chunk = min(len, bs - offset);

        CacheLine* line = c.lookup(addr);
        if (line != nullptr) {
            // hit. touch updates the bookkeeping that lru and lfu need (fifo ignores hits on purpose).
            c.touch(*line);
        } else {
            // miss. this is the one stall cycle for this level.
            misses++;
            line = &fillFromBelow(hartId, level, c, base, misses);
        }
        memcpy(out, line->data.data() + offset, chunk);

        addr += chunk;
        out += chunk;
        len -= chunk;
    }
}

// writes len bytes at addr into this level, following this level's write policy.
// same chunking as readLevel. what happens on a hit or a miss depends on write-back vs write-through.
void MemSystem::writeLevel(uint32_t hartId, uint32_t level, uint32_t addr, const uint8_t* in, uint32_t len, uint32_t& misses) {
    // past the last cache level the bytes go to ram
    if (level > cacheLevels) {
        ramWrite(addr, in, len);
        return;
    }
    Cache& c = *cacheAt(hartId, level);
    uint32_t bs = c.blockSize();
    while (len > 0) {
        uint32_t base = c.blockBase(addr);
        uint32_t offset = addr - base;
        uint32_t chunk = min(len, bs - offset);

        CacheLine* line = c.lookup(addr);
        if (line != nullptr) {
            // hit means to update the line, then either defer (write-back) or push the write down (write-through)
            c.touch(*line);
            memcpy(line->data.data() + offset, in, chunk);
            if (c.isWriteBack()) {
                // write-back means that only this level changed, so it is now the only up to date copy. mark it dirty
                // so that it gets written down when it is eventually evicted or flushed.
                line->dirty = true;
            } else {
                // write-through
                // the level below must see the write right now so this line is never dirty.
                writeLevel(hartId, level + 1, addr, in, chunk, misses);
            }
        } else {
            misses++;
            if (c.isWriteBack()) {
                // write-allocate: fetch the block, then write into it and mark it dirty
                line = &fillFromBelow(hartId, level, c, base, misses);
                memcpy(line->data.data() + offset, in, chunk);
                line->dirty = true;
            } else {
                // no-write-allocate
                // do not bring the block in, just send the write down
                writeLevel(hartId, level + 1, addr, in, chunk, misses);
            }
        }

        addr += chunk;
        in += chunk;
        len -= chunk;
    }
}

// the unlocked read. the caller already holds the bus lock.
// the bytes come back as an array in memory order and then get put together little endian
// (the lowest address is the least significant byte) which is what risc-v uses.
uint32_t MemSystem::readLocked(uint32_t hartId, uint32_t paddr, uint32_t width, uint32_t& misses) {
    uint8_t bytes[4] = {0, 0, 0, 0};
    readLevel(hartId, 1, paddr, bytes, width, misses);
    uint32_t value = 0;
    for (uint32_t i = 0; i < width; i++) {
        value |= static_cast<uint32_t>(bytes[i]) << (8 * i);
    }
    return value;
}

// the unlocked write. the caller already holds the bus lock (and the reservation lock).
void MemSystem::writeLocked(uint32_t hartId, uint32_t paddr, uint32_t width, uint32_t value, uint32_t& misses) {
    // split the value into bytes, lowest byte first (little endian). only the first width bytes get used.
    uint8_t bytes[4];
    for (uint32_t i = 0; i < 4; i++) {
        bytes[i] = static_cast<uint8_t>((value >> (8 * i)) & 0xFFu);
    }

    // A store needs ownership. If this HART does not already hold the line as Exclusive or Modified,
    // every other copy is invalidated first (dirty ones are written back so no bytes are lost).
    bool coh = coherent();
    if (coh && !ownsExclusively(hartId, paddr, width)) {
        // MESI state belongs to a whole line, so the writer becomes Modified for the whole of its L1/L2
        // lines, not just the stored bytes. Other HARTs must drop everything those lines cover.
        // so we widen the range from [paddr, paddr + width) out to the edges of this hart's own blocks
        
        // lo goes down to the start of the lowest block and hi goes up to the end of the highest block.
        // (this is the fix for a bug where another hart kept a shared copy of the rest of a big l1 line.)
        uint64_t lo = paddr;
        uint64_t hi = static_cast<uint64_t>(paddr) + width;
        for (uint32_t level = 1; level <= min(2u, cacheLevels); level++) {
            Cache& c = *cacheAt(hartId, level);
            lo = min<uint64_t>(lo, c.blockBase(paddr));
            hi = max<uint64_t>(hi, static_cast<uint64_t>(c.blockBase(static_cast<uint32_t>(hi - 1))) + c.blockSize());
        }
        snoopInvalidate(hartId, static_cast<uint32_t>(lo), static_cast<uint32_t>(hi - lo));
    }
    writeLevel(hartId, 1, paddr, bytes, width, misses);
    // the writer ends up Modified
    if (coh) {
        markModified(hartId, paddr, width);
    }
}

// a normal load. take the bus lock for the whole walk so that only one hart is inside the caches at a time.
uint32_t MemSystem::read(uint32_t hartId, uint32_t paddr, uint32_t width, uint32_t& misses) {
    lock_guard<mutex> bus(busMutex);
    return readLocked(hartId, paddr, width, misses);
}

// a normal store. it takes the reservation lock first and then the bus lock (always this order, see the
// lock order at the top of memsys.hpp). after the write, any lr reservation that overlaps the written bytes
// is cancelled, on every hart, because somebody changed the word that was reserved.
void MemSystem::write(uint32_t hartId, uint32_t paddr, uint32_t width, uint32_t value, uint32_t& misses) {
    lock_guard<mutex> res(resMutex);
    lock_guard<mutex> bus(busMutex);
    writeLocked(hartId, paddr, width, value, misses);
    invalidateReservations(paddr, width);
}

// an amo is performed at memory, so no cache may hold a stale or newer/dirty copy of the word.
// dirty copies are written back and every copy is dropped first, then the rmw runs on ram under one lock.
// the hartId parameter has no name because an amo does not depend on which hart asked for it.
// (rmw = read-modify-write. atomicRMW does the read, the arithmetic and the write while holding the ram lock,
// so no other hart can sneak in between the read and the write.)
uint32_t MemSystem::amo(uint32_t, uint32_t paddr, uint32_t operand, AmoOp op, uint32_t& misses) {
    lock_guard<mutex> res(resMutex);
    lock_guard<mutex> bus(busMutex);

    flushInvalidate(paddr, 4);
    uint32_t old = memory.atomicRMW(paddr, operand, op);
    invalidateReservations(paddr, 4);

    // the access went all the way to RAM, so it missed in every level that exists
    misses += cacheLevels;
    return old;
}

// lr.w a normal load that also remembers the address. the sc.w that follows checks that reservation.
uint32_t MemSystem::loadReserved(uint32_t hartId, uint32_t paddr, uint32_t& misses) {
    lock_guard<mutex> res(resMutex);
    lock_guard<mutex> bus(busMutex);

    uint32_t value = readLocked(hartId, paddr, 4, misses);
    reservations[hartId] = {true, paddr};

    return value;
}

// sc.w only writes if this hart still holds a reservation for exactly this address.
// the reservation lock is held for the whole function so that the check and the write happen as one step.
// if any other write to the word happened since the lr.w then invalidateReservations already cleared the
// reservation, so success is false and nothing is written.
bool MemSystem::storeConditional(uint32_t hartId, uint32_t paddr, uint32_t value, uint32_t& misses) {
    lock_guard<mutex> res(resMutex);
    lock_guard<mutex> bus(busMutex);

    Reservation& mine = reservations[hartId];
    bool success = mine.valid && mine.addr == paddr;

    // sc always consumes the reservation
    // (whether it worked or not, you need to do another lr.w before trying another sc.w)
    mine.valid = false;
    if (success) {
        writeLocked(hartId, paddr, 4, value, misses);
        // other HARTs' reservations on this word die too
        invalidateReservations(paddr, 4);
    }
    return success;
}

// an amo runs at memory, so no cache may keep a stale or newer or dirty copy of the word.

// every HART pushes its dirty private data down the normal way (L1 -> L2 -> shared level). Going through the
// levels, instead of straight to RAM, makes sure no level is left holding an older copy of the neighbouring
// bytes of a line.
// dirty L3 lines that overlap go to RAM.
// every overlapping copy, in every cache, is dropped.

// writing the l1 line straight to ram and dropping it left an older dirty l2
// line behind, and that old line later overwrote the newer bytes in ram.)
void MemSystem::flushInvalidate(uint32_t paddr, uint32_t len) {
    if (cacheLevels == 0) {
        return;
    }
    // clean every hart's private caches
    for (uint32_t h = 0; h < numHarts; h++) {
        writeBackPrivate(h, paddr, len);
    }
    // l3 is shared so it is only visited once. dirty data goes to ram, then the line is dropped.
    if (cacheLevels >= 3) {
        vector<CacheLine*> found;
        l3->findOverlapping(paddr, len, found);
        for (CacheLine* line : found) {
            if (line->dirty) {
                ramWrite(l3->lineBase(*line), line->data.data(), l3->blockSize());
            }
            line->valid = false;
            line->dirty = false;
            line->state = Mesi::Invalid;
        }
    }
    // drop whatever is left of the word in every private cache. everything is already clean by now
    // so nothing is lost by dropping it.
    for (uint32_t h = 0; h < numHarts; h++) {
        for (uint32_t level = 1; level <= min(2u, cacheLevels); level++) {
            vector<CacheLine*> found;
            cacheAt(h, level)->findOverlapping(paddr, len, found);
            for (CacheLine* line : found) {
                line->valid = false;
                line->dirty = false;
                line->state = Mesi::Invalid;
            }
        }
    }
}

// pushes every dirty line down one level at a time
// this does not remove any line from the cache, it only cleans them (dirty = false) so that ram has
// the newest data. it is meant for the end of a run or for a test that wants to compare ram contents.
void MemSystem::flushAll() {
    lock_guard<mutex> bus(busMutex);

    // start with l1 first, then l2, then l3, so that the newest data ends up in RAM.
    // doing it in this order matters: an l1 line is newer than the l2 copy of the same bytes, so l1 has to be
    // written down first and l2 after, and l3 last so it pushes the final result to ram.
    for (uint32_t level = 1; level <= cacheLevels; level++) {
        // l3 is shared so only one cache exists at that level. l1 and l2 have one per hart.
        uint32_t count = (level == 3) ? 1 : static_cast<uint32_t>(reservations.size());

        for (uint32_t h = 0; h < count; h++) {
            Cache& c = *cacheAt(h, level);

            for (CacheLine& line : c.allLines()) {
                if (line.valid && line.dirty) {
                    uint32_t ignored = 0;
                    writeLevel(h, level + 1, c.lineBase(line), line.data.data(), c.blockSize(), ignored);
                    line.dirty = false;
                }
            }
        }
    }
}

// coherency
// coherency is the rule that guarantees that every private cache so the l1 and l2 cache
// doesn't have a stale value.
// e.g. if hart 0 and hart 1 read int x = 5, then hart 0 changes it to x = 10. then the value
// inside hart 1 is now stale.

// every function below is called with busMutex held, so there is only ever one
// thread running essentially.

// directory only: remember that hartId may now hold every granule in [addr, addr + len).
// a granule is the unit the directory keeps track of. each granule has a bitmask with one bit per hart.
void MemSystem::dirAdd(uint32_t hartId, uint32_t addr, uint32_t len) {
    uint64_t end = static_cast<uint64_t>(addr) + len;
    // g starts at the granule that holds addr and goes up until its first byte is past the end of the range.
    for (uint64_t g = addr >> granuleBits; (g << granuleBits) < end; g++) {
        directory[static_cast<uint32_t>(g)] |= (1u << hartId);
    }
}

// works out which other harts a transaction has to talk to. 
// snoopsSent counts how many harts were contacted, which is how you can see that dir sends fewer messages.
std::vector<uint32_t> MemSystem::targets(uint32_t requester, uint32_t addr, uint32_t len) {
    std::vector<uint32_t> result;
    if (coherence == Coherence::Snoop) {
        // snooping broadcast every request to all other harts and checks every single private cache.
        for (uint32_t h = 0; h < numHarts; h++) {
            if (h != requester) {
                result.push_back(h);
            }
        }
        stats.snoopsSent += result.size();
        return result;
    }

    // directory affects only the harts listed for the granules in the range are affected.
    // we or together the bitmasks of every granule the range touches (a range can span more than one).
    stats.dirLookups++;
    uint32_t mask = 0;
    uint64_t end = static_cast<uint64_t>(addr) + len;
    for (uint64_t g = addr >> granuleBits; (g << granuleBits) < end; g++) {
        auto it = directory.find(static_cast<uint32_t>(g));
        if (it != directory.end()) {
            mask |= it->second;
        }
    }
    // turn the bitmask into a list of hart ids, leaving out the requester itself
    for (uint32_t h = 0; h < numHarts; h++) {
        if (h != requester && (mask & (1u << h)) != 0) {
            result.push_back(h);
        }
    }

    stats.snoopsSent += result.size();
    return result;
}

// writes bytes into the level below. private caches are not allocated into (the bytes just update a line
// that is already there), L3 is a normal write, and past the last level the bytes go to RAM.

// this is different from writeLevel on purpose. writeLevel would allocate a line on a miss (and could
// evict another line in the middle of a flush), while pushDown only updates what is already there.
void MemSystem::pushDown(uint32_t hartId, uint32_t level, uint32_t addr, const uint8_t* in, uint32_t len) {
    if (level > cacheLevels) {
        ramWrite(addr, in, len);
        return;
    }
    // l3 goes through the normal write path (its own write policy decides what happens)
    if (level == 3) {
        uint32_t ignored = 0;
        writeLevel(hartId, 3, addr, in, len, ignored);
        return;
    }
    Cache& c = *cacheAt(hartId, level);
    uint32_t bs = c.blockSize();
    while (len > 0) {
        uint32_t base = c.blockBase(addr);
        uint32_t chunk = min(len, bs - (addr - base));
        // peek looks for the line without counting a hit or a miss and without changing lru/lfu bookkeeping,
        // because a write-back is not a real access.
        CacheLine* line = c.peek(addr);
        if (line != nullptr) {
            // the line is here, so update it
            memcpy(line->data.data() + (addr - base), in, chunk);
            if (c.isWriteBack()) {
                line->dirty = true;
            } else {
                pushDown(hartId, level + 1, addr, in, chunk);
            }
        } else {
            // the line is not here, so skip this level and keep going down
            pushDown(hartId, level + 1, addr, in, chunk);
        }
        addr += chunk;
        in += chunk;
        len -= chunk;
    }
}

// L1 first, then L2, so the newest data is written last and ends up in the shared level.
// afterwards none of this hart's lines that overlap the range are dirty any more. the lines are still valid
// and keep their data, they are just clean.
void MemSystem::writeBackPrivate(uint32_t hartId, uint32_t addr, uint32_t len) {
    for (uint32_t level = 1; level <= min(2u, cacheLevels); level++) {
        Cache& c = *cacheAt(hartId, level);
        // every line at this level that has at least one byte inside the range
        vector<CacheLine*> found;
        c.findOverlapping(addr, len, found);
        for (CacheLine* line : found) {
            if (line->dirty) {
                // the whole line is pushed down, not only the overlapping bytes, because the line is the
                // unit that is dirty and the rest of it may be newer than what is below too.
                pushDown(hartId, level + 1, c.lineBase(*line), line->data.data(), c.blockSize());
                line->dirty = false;
                stats.writebacks++;
            }
        }
    }
}

// what a read miss tells the other harts (BusRd).
// for each target hart, write back anything dirty, then every copy it has of the range drops to shared
// because now at least two harts hold it. returns true if any other hart had a copy, which tells the
// requester to install its own copy as shared instead of exclusive.
bool MemSystem::snoopRead(uint32_t requester, uint32_t addr, uint32_t len) {
    bool anyCopy = false;
    for (uint32_t h : targets(requester, addr, len)) {
        // a modified copy writes back first, then every copy drops to Shared
        writeBackPrivate(h, addr, len);
        for (uint32_t level = 1; level <= min(2u, cacheLevels); level++) {
            vector<CacheLine*> found;
            cacheAt(h, level)->findOverlapping(addr, len, found);
            for (CacheLine* line : found) {
                line->state = Mesi::Shared;
                anyCopy = true;
            }
        }
    }
    stats.busReads++;
    return anyCopy;
}

// what a write tells the other harts when it does not own the line yet (BusRdX / upgrade).
// for each target hart, write back anything dirty, then throw away every copy of the range.
// after this the writer is the only hart that has the data.
void MemSystem::snoopInvalidate(uint32_t requester, uint32_t addr, uint32_t len) {
    for (uint32_t h : targets(requester, addr, len)) {
        // write dirty bytes down first: the line may hold other bytes the writer does not touch
        writeBackPrivate(h, addr, len);
        for (uint32_t level = 1; level <= min(2u, cacheLevels); level++) {
            vector<CacheLine*> found;
            cacheAt(h, level)->findOverlapping(addr, len, found);
            for (CacheLine* line : found) {
                line->valid = false;
                line->dirty = false;
                line->state = Mesi::Invalid;
                stats.invalidations++;
            }
        }
    }
    stats.busInvalidates++;
}

// can this hart write without telling the other harts? (the answer is yes only for e or m)
bool MemSystem::ownsExclusively(uint32_t hartId, uint32_t addr, uint32_t len) {
    // every L1 block the store touches must be held as Exclusive or Modified. A store that straddles two
    // blocks and owns only one of them still has to go on the bus for the other. An L2 copy, if present,
    // must not be Shared either.

    // (a missing line counts as not owned too: if we do not have the line then we cannot be sure
    // nobody else does.)
    Cache& l1c = *cacheAt(hartId, 1);
    uint64_t end = static_cast<uint64_t>(addr) + len;
    for (uint64_t b = l1c.blockBase(addr); b < end; b += l1c.blockSize()) {
        const CacheLine* line = l1c.peek(static_cast<uint32_t>(b));
        if (line == nullptr || line->state == Mesi::Shared) {
            return false;
        }
    }
    if (cacheLevels >= 2) {
        vector<CacheLine*> found;
        cacheAt(hartId, 2)->findOverlapping(addr, len, found);
        for (CacheLine* line : found) {
            if (line->state == Mesi::Shared) {
                return false;
            }
        }
    }
    return true;
}

// after a store the writer's lines that hold the written bytes are modified.
// this is also what turns an exclusive line into a modified one without any bus traffic.
void MemSystem::markModified(uint32_t hartId, uint32_t addr, uint32_t len) {
    for (uint32_t level = 1; level <= min(2u, cacheLevels); level++) {
        vector<CacheLine*> found;
        cacheAt(hartId, level)->findOverlapping(addr, len, found);
        for (CacheLine* line : found) {
            line->state = Mesi::Modified;
        }
    }
}