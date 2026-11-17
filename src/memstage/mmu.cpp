#include "mmu.hpp"
#include <stdexcept>

using namespace std;

// page table entry bits  
// V=0 R=1 W=2 X=3 U=4 G=5 A=6 D=7, PPN = bits 31:10
static const uint32_t PTE_V = 1u << 0;
static const uint32_t PTE_R = 1u << 1;
static const uint32_t PTE_W = 1u << 2;
static const uint32_t PTE_X = 1u << 3;
static const uint32_t PTE_U = 1u << 4;
static const uint32_t PTE_G = 1u << 5;
static const uint32_t PTE_A = 1u << 6;
static const uint32_t PTE_D = 1u << 7;

Mmu::Mmu(Hart& h, Memory& m, const Config& config)
    : hart(h), memory(m), hartId(h.getCSRregister(0xF14)), slots(config.tlb) {
    if (config.tlbE == "fifo") {
        policy = 0;
    } else if (config.tlbE == "lru") {
        policy = 1;
    } else if (config.tlbE == "lfu") {
        policy = 2;
    } else {
        throw runtime_error("TLB eviction policy must be fifo, lru or lfu, got '" + config.tlbE + "'");
    }
    tlb.resize(slots);
}

void Mmu::flushAll() {
    // just mark everything as invalid so it can reuse the space.
    for (TlbEntry& e : tlb) {
        e.valid = false;
    }
}

TlbEntry* Mmu::findEntry(uint32_t vaddr) {
    // need to walk through the tlb and find a valid page
    for (TlbEntry& e : tlb) {
        if (!e.valid) {
            continue;
        }

        // a level-1 entry covers a 4 MiB page, so it matches on the top 10 bits. 
        // meanwhile a level-0 entry matches on the top 20.
        uint32_t vpn = (e.level == 1) ? (vaddr >> 22) : (vaddr >> 12);
        if (e.vpn == vpn) {
            return &e;
        }
    }
    return nullptr;
}

// puts a translation in the tlb. 
void Mmu::insertEntry(const TlbEntry& entry) {
    // if we have aren't allowed slots then we can't use the tlb.
    if (slots == 0) {
        return;
    }

    // an empty slot is used first
    TlbEntry* victim = nullptr;
    for (TlbEntry& e : tlb) {
        if (!e.valid) {
            victim = &e;
            break;
        }
    }

    // otherwise the tlb policy picks the victim.
    if (victim == nullptr) {
        victim = &tlb[0];
        for (uint32_t i = 1; i < slots; i++) {
            TlbEntry& cand = tlb[i];
            bool better = false;

            // according to the policies, if we find a better canditate then we raise the flag and evict them and call it a day.
            if (policy == 0) {
                better = cand.insertOrder < victim->insertOrder;
            } else if (policy == 1) {
                better = cand.lastUse < victim->lastUse;
            } else {
                better = cand.useCount < victim->useCount ||
                         (cand.useCount == victim->useCount && cand.insertOrder < victim->insertOrder);
            }
            if (better) {
                victim = &cand;
            }
        }
    }

    // update the new entry.
    clock++;
    *victim = entry;
    victim->valid = true;
    victim->insertOrder = clock;
    victim->lastUse = clock;
    victim->useCount = 1;
}

// reads one page table entry. 
// the walk goes through the caches when a reader is attached.
bool Mmu::readPte(uint64_t paddr, uint32_t& pte, uint32_t& cycles) {
    if (reader != nullptr) {
        return reader->readPte(hartId, paddr, pte, cycles);
    }

    // make sure it is in bounds.
    if (paddr > 0xFFFFFFFFull || !memory.inBounds(static_cast<uint32_t>(paddr), 4)) {
        return false;
    }
    pte = memory.readLE(static_cast<uint32_t>(paddr), 4);
    return true;
}

// permission check and address assembly. 
MmuStatus Mmu::finish(const TlbEntry& e, uint32_t vaddr, AccessType type, uint32_t& paddr) {
    // a page fault needs r for a load, w for a store, x for a fetch.

    bool allowed = (type == AccessType::Fetch) ? e.x : (type == AccessType::Load) ? e.r : e.w;
    if (!allowed) {
        return MmuStatus::PageFault;
    }
    
    // build the physical address
    uint64_t pa;
    if (e.level == 1) {
        // for a 4 mib page, the ppn[1] is concatenated with the 22-bit offset
        pa = (static_cast<uint64_t>(e.ppn) << 22) | (vaddr & 0x3FFFFFu);
    } else {
        // for a 4 kib page, the ppn[1:0] is concatenated with the 12-bit offset
        pa = (static_cast<uint64_t>(e.ppn) << 12) | (vaddr & 0xFFFu);
    }

    // physical addresses are 34 bits, RAM indexes are 32. Anything above is outside RAM.
    if (pa > 0xFFFFFFFFull) {
        return MmuStatus::AccessFault;
    }

    paddr = static_cast<uint32_t>(pa);
    return MmuStatus::Ok;
}

MmuStatus Mmu::translate(uint32_t vaddr, AccessType type, uint32_t& paddr, uint32_t& cycles) {
    cycles = 0;

    // page table entry is a 4 byte number
    // ppn[31:10] | RSW | D A G U X W R V 
    // where ppn is the physical page number
    // rsw is reserved for supervisor software
    // first 8 bits are the permission/status bits.

    // satp needs to be always checked first. 
    // aka check the mode or if bit 31 = 0. 

    // if the mmu is off then the satp is hardwired to 0
    // so we need to cover that switch too.
    uint32_t satp = hart.getCSRregister(0x180);

    lock_guard<mutex> guard(mtx);

    // a different satp means a different page table, so every cached translation would be stale
    // stale meaning that the cache version is outdated.
    if (satp != lastSatp) {
        flushAll();
        lastSatp = satp;
    }

    if ((satp >> 31) == 0) {
        paddr = vaddr;
        return MmuStatus::Ok;
    }

    // check the tlb first
    if (slots > 0) {
        TlbEntry* hit = findEntry(vaddr);
        if (hit != nullptr) {
            hitCount++;
            clock++;
            hit->lastUse = clock;
            hit->useCount++;
            return finish(*hit, vaddr, type, paddr);
        }
    }

    // if we get a tlb miss or there is no tlb.
    // this means we need to do a two-level walk. 
    // a miss costs a cycle, plus the cache misses of the PTE reads.
    missCount++;
    cycles = 1;

    // get the virtual page number
    uint32_t vpn1 = (vaddr >> 22) & 0x3FFu;
    uint32_t vpn0 = (vaddr >> 12) & 0x3FFu;
    uint64_t root = static_cast<uint64_t>(satp & 0x3FFFFFu) << 12;

    uint32_t pte = 0;
    if (!readPte(root + static_cast<uint64_t>(vpn1) * 4, pte, cycles)) {
        return MmuStatus::AccessFault;
    }
    if ((pte & PTE_V) == 0) {
        return MmuStatus::PageFault;
    }
    // w = 1 and r = 0 is a reserved encoding in sv32, so it is always a page fault
    if ((pte & PTE_R) == 0 && (pte & PTE_W) != 0) {
        return MmuStatus::PageFault;
    }

    // level 1 is the top/outer table of the page table
    // level 2 is the bottom/inner table of the page table
    TlbEntry leaf;

    if ((pte & (PTE_R | PTE_W | PTE_X)) != 0) {
        // leaf at level 1 is a 4 MiB megapage. 
        // it must be 4 MiB aligned, so ppn[0] (bits 19:10) has to be 0.
        if (((pte >> 10) & 0x3FFu) != 0) {
            return MmuStatus::PageFault;
        }
        leaf.level = 1;
        leaf.vpn = vaddr >> 22;
        leaf.ppn = pte >> 20;

    } else {
        // it is in the level 0 of the page table 

        // get the pointer to the level-0 table
        uint64_t next = (static_cast<uint64_t>(pte >> 10) << 12) + static_cast<uint64_t>(vpn0) * 4;
        if (!readPte(next, pte, cycles)) {
            return MmuStatus::AccessFault;
        }
        if ((pte & PTE_V) == 0) {
            return MmuStatus::PageFault;
        }
        // reserved encoding so w without r
        if ((pte & PTE_R) == 0 && (pte & PTE_W) != 0) {
            return MmuStatus::PageFault;
        }
        // there must be a leaf by level 0
        if ((pte & (PTE_R | PTE_W | PTE_X)) == 0) {
            return MmuStatus::PageFault;
        }

        leaf.level = 0;
        leaf.vpn = vaddr >> 12;
        leaf.ppn = pte >> 10;
    }

    // copy the permissions bits but the idea is that we want to insert the page table entry into tlb
    leaf.r = (pte & PTE_R) != 0;
    leaf.w = (pte & PTE_W) != 0;
    leaf.x = (pte & PTE_X) != 0;
    leaf.u = (pte & PTE_U) != 0;
    leaf.g = (pte & PTE_G) != 0;
    leaf.a = (pte & PTE_A) != 0;
    leaf.d = (pte & PTE_D) != 0;

    // then we finalyy insert the page table entry into the tlb and then we can return the physical address.
    insertEntry(leaf);
    return finish(leaf, vaddr, type, paddr);
}

void Mmu::sfenceVma(bool allAddresses, uint32_t vaddr) {
    if (slots == 0) {
        return;
    }
    lock_guard<mutex> guard(mtx);

    // flush all addresses
    if (allAddresses) {
        flushAll();
        return;
    }

    // otherwise flush that one page.
    TlbEntry* e = findEntry(vaddr);
    if (e != nullptr) {
        e->valid = false;
    }
}