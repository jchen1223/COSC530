#include "cache.hpp"
#include <algorithm>
#include <cctype>
#include <stdexcept>

using namespace std;

Cache::Cache(const string& levelName, const string& type, uint32_t sizeBytes,
             uint32_t blockExp, const string& write, const string& evict)
    : name(levelName) {
    // block size is 2^blockExp bytes
    if (blockExp < 2 || blockExp > 12) {
        throw runtime_error(name + " block size exponent must be 2..12, got " + to_string(blockExp));
    }
    blockBits = blockExp;
    blockBytes = 1u << blockExp;

    if (sizeBytes == 0 || sizeBytes % blockBytes != 0) {
        throw runtime_error(name + " cache size must be a non-zero multiple of its block size");
    }
    uint32_t totalBlocks = sizeBytes / blockBytes;

    // write policy
    if (write == "wb") {
        writeBackPolicy = true;
    } else if (write == "wt") {
        writeBackPolicy = false;
    } else {
        throw runtime_error(name + " write policy must be wt or wb, got '" + write + "'");
    }

    // eviction policy
    if (evict == "fifo") {
        policy = EvictPolicy::Fifo;
    } else if (evict == "lru") {
        policy = EvictPolicy::Lru;
    } else if (evict == "lfu") {
        policy = EvictPolicy::Lfu;
    } else {
        throw runtime_error(name + " eviction policy must be fifo, lru or lfu, got '" + evict + "'");
    }

    // cache type: dm (1 way), fa (every block is a way of the one set), sa,<n> (2^n ways)
    if (type == "dm") {
        assoc = CacheAssoc::DirectMapped;
        numWays = 1;
    } else if (type == "fa") {
        assoc = CacheAssoc::FullyAssociative;
        numWays = totalBlocks;
    } else if (type.rfind("sa,", 0) == 0) {
        string digits = type.substr(3);
        bool allDigits = !digits.empty() && digits.size() <= 2 &&
            all_of(digits.begin(), digits.end(), [](unsigned char c) { return isdigit(c) != 0; });
        if (!allDigits || stoul(digits) > 16) {
            throw runtime_error(name + " set-associative type must be sa,<0..16>, got '" + type + "'");
        }
        assoc = CacheAssoc::SetAssociative;
        numWays = 1u << stoul(digits);
    } else {
        throw runtime_error(name + " cache type must be dm, fa or sa,<n>, got '" + type + "'");
    }

    if (numWays > totalBlocks || totalBlocks % numWays != 0) {
        throw runtime_error(name + " cache has " + to_string(totalBlocks) + " blocks, which cannot be split into " +
                            to_string(numWays) + " ways");
    }
    numSets = totalBlocks / numWays;

    lines.resize(static_cast<size_t>(numSets) * numWays);
    for (CacheLine& line : lines) {
        line.data.assign(blockBytes, 0);
    }
}

// cache block is the exact fixed size chunk of bytes the cache grabs from ram at one time.
// this is also how we build the physical address too.

// the virtual address is the pc. though the physical addresses are the indices into memory.

// the set is the block number modulo the number of sets,
uint32_t Cache::setIndex(uint32_t paddr) const {
    return (paddr >> blockBits) % numSets;
}
// the block number is paddr / blockBytes. 
uint32_t Cache::tagOf(uint32_t paddr) const {
    return (paddr >> blockBits) / numSets;
}

// the tag is whatever is left over. a fully-associative cache has one set, so the tag is the block number.
uint32_t Cache::lineBase(const CacheLine& line) const {
    uint32_t index = static_cast<uint32_t>(&line - lines.data());
    uint32_t set = index / numWays;
    return (line.tag * numSets + set) << blockBits;
}

// hit/miss is decided by a valid tag match inside the one set the address maps to.
CacheLine* Cache::lookup(uint32_t paddr) {
    uint32_t set = setIndex(paddr);
    uint32_t tag = tagOf(paddr);
    for (uint32_t w = 0; w < numWays; w++) {
        CacheLine& line = lines[static_cast<size_t>(set) * numWays + w];
        if (line.valid && line.tag == tag) {
            hitCount++;
            return &line;
        }
    }
    missCount++;
    return nullptr;
}

// wrote twice so that read only callers can inspect it while also non read only callers can also inspect the cache.
CacheLine* Cache::peek(uint32_t paddr) {
    uint32_t set = setIndex(paddr);
    uint32_t tag = tagOf(paddr);
    for (uint32_t w = 0; w < numWays; w++) {
        CacheLine& line = lines[static_cast<size_t>(set) * numWays + w];
        if (line.valid && line.tag == tag) {
            return &line;
        }
    }
    return nullptr;
}

const CacheLine* Cache::peek(uint32_t paddr) const {
    return const_cast<Cache*>(this)->peek(paddr);
}

// walks the blocks the byte range touches and peeks each one, so the cost depends on the range, not the cache size.
void Cache::findOverlapping(uint32_t paddr, uint32_t len, std::vector<CacheLine*>& found) {
    // need to know the end of our walk so we calculate it
    uint64_t end = static_cast<uint64_t>(paddr) + len;

    // then walk through all the blocks.
    for (uint64_t b = blockBase(paddr); b < end; b += blockBytes) {
        CacheLine* line = peek(static_cast<uint32_t>(b));
        if (line != nullptr) {
            found.push_back(line);
        }
    }
}

// lru needs a when was this used last refreshed on every hit, and lfu needs its use counter incremented.
// fifo ignores hits on purpose.
void Cache::touch(CacheLine& line) {
    clock++;
    line.lastUse = clock;
    line.useCount++;
}

CacheLine& Cache::fill(uint32_t paddr, const uint8_t* block, Eviction& evicted) {
    uint32_t set = setIndex(paddr);
    size_t first = static_cast<size_t>(set) * numWays;

    // an empty way is always preferred over throwing something out
    CacheLine* victim = nullptr;
    for (uint32_t w = 0; w < numWays; w++) {
        if (!lines[first + w].valid) {
            victim = &lines[first + w];
            break;
        }
    }

    // otherwise the set is full, so the configured policy picks the victim
    if (victim == nullptr) {
        victim = &lines[first];
        for (uint32_t w = 1; w < numWays; w++) {
            CacheLine& cand = lines[first + w];
            bool better = false;
            switch (policy) {
                case EvictPolicy::Fifo:
                    better = cand.insertOrder < victim->insertOrder;
                    break;
                case EvictPolicy::Lru:
                    better = cand.lastUse < victim->lastUse;
                    break;
                case EvictPolicy::Lfu:
                    // fewest uses wins; the oldest line breaks a tie
                    better = cand.useCount < victim->useCount ||
                             (cand.useCount == victim->useCount && cand.insertOrder < victim->insertOrder);
                    break;
            }
            if (better) {
                victim = &cand;
            }
        }
    }

    // hand a dirty victim back to the caller so it can be written down. A clean victim is just dropped.
    evicted.dirty = victim->valid && victim->dirty;
    if (evicted.dirty) {
        evicted.addr = lineBase(*victim);
        evicted.data = victim->data;
    }

    // install the new block
    clock++;
    victim->valid = true;
    victim->dirty = false;
    victim->tag = tagOf(paddr);
    victim->insertOrder = clock;
    victim->lastUse = clock;
    victim->useCount = 1;
    victim->data.assign(block, block + blockBytes);
    return *victim;
}