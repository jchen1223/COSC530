# RUBRIC.6.md — Part VI: Memory Stage

## Files referenced in this write-up

* memstage/memstage.hpp
* memstage/memstage.cpp
* memstage/memsys.hpp
* memstage/memsys.cpp
* memstage/cache.hpp
* memstage/cache.cpp
* memstage/mmu.hpp
* memstage/mmu.cpp
* memory/memory.hpp, memory/memory.cpp (Part I file, gained inBounds(), readLE()/writeLE(), readBlock()/writeBlock(), atomicRMW() with AmoOp, and a RAM mutex)
* decode/decode.cpp (Part IV file, changed to set CTRL_AMO, to include AMO/LR/SC in the load-use hazard, and to take a hold input)
* execute/execute.hpp, execute/execute.cpp (Part V files, changed so falling_edge takes hold and squash, and so held operands are pinned)
* fetch/fetch.hpp, fetch/fetch.cpp (Part III file, changed to translate the pc through the MMU)
* pipeline/pipeline.hpp (CTRL_AMO flag added)
* registers/registers.hpp (four new ParkReason values)
* main.cpp (driver code for the Part VI demo)
* makefile (the four memstage .cpp files added to SRCS, makefile:13-16)

Line numbers below refer to the files in memstage/, decode/ and fetch/ as submitted. For memory.cpp, execute.cpp, registers.hpp and pipeline.hpp the changes are small, so they are cited by function name.

The writeback stage does not exist until a later part. main.cpp keeps a mock MEM/WB register commit (it only writes rd) so the memory stage, stalls, faults and forwarding can run inside the real pipeline. CSR writes, including writes to SATP, belong to writeback, so the Part VI demo itself never turns the MMU on. The MMU was tested with hand-built page tables and with mmu.elf using a mock CSR write (see Category G).

---

## Score Summary

| Category                                   | Max      | Self-Assessed |
| ------------------------------------------ | -------- | ------------- |
| A — Build and Structure                    | 0.5      | 0.5           |
| B — Load/Store and Extension               | 3.0      | 3.0           |
| C — Cache Hierarchy and Lookup             | 3.0      | 3.0           |
| D — Associativity and Eviction             | 2.5      | 2.5           |
| E — Write Policies                         | 2.0      | 2.0           |
| F — Cache Coherency (MESI)                 | 3.5      | 3.5           |
| G — MMU and TLB (SV32)                     | 3.5      | 3.5           |
| H — Structural Stalls                      | 2.0      | 2.0           |
| **Total**                                  | **20.0** | **20.0**      |

Known limitations are listed at the end. They are choices I made and explain.

---

## How the memory stage is organized

There are four layers, and each one only talks to the one below it:

* **MemStage** (memstage.cpp) is the pipeline stage. It works out what the instruction wants and counts stall cycles. It never touches a cache or RAM.
* **MemSystem** (memsys.cpp) is the single door for every data access. It translates, bounds-checks, walks the levels, and keeps the caches coherent.
* **Cache** (cache.cpp) is one level. It knows only its own lines.
* **Mmu** (mmu.cpp) turns virtual addresses into physical addresses.

This is the same two-phase pattern as the earlier parts. MemStage::rising_edge() (memstage.cpp:85-206) reads the EX/MEM latch and writes only next. falling_edge() (memstage.cpp:208-224) latches next into current (the MEM/WB latch), or publishes a bubble for a stall or a fault.

This was absolutely brutal and I should've probably bothered Sir Daniel Joy over this.

---

## Category A — Build and Structure (0.5 pts)

**Justification:** The memory stage is in its own folder with one header and one source file per job (memstage, memsys, cache, mmu). The makefile lists all four .cpp files in SRCS (makefile:13-16). The project builds with g++ -std=c++23 -Wall -Wextra with no warnings and no errors and uses only the C++ standard library. All integers are fixed width (uint8_t, uint32_t, uint64_t). Addresses that can reach the top of the 32-bit range are widened to uint64_t before an end address is computed, so no range check can wrap around (for example memsys.cpp:80, 504, 530 and cache.cpp:131). Bad cache settings do not get through: the Cache constructor checks every setting and throws a runtime_error with a message (cache.cpp:8-73), and MemSystem throws for a bad -cC value (memsys.cpp:14-24).

---

## Category B — Load/Store and Extension (3.0 pts)

**Justification:** MemStage::rising_edge() first passes the instruction through unchanged (memstage.cpp:108), so every non-memory instruction is untouched. It then tells loads, stores and atomics apart from flags that decode already set (memstage.cpp:119-125), not from the opcode.

* **Width.** widthFromMemop() (memstage.cpp:15-24) reads the two low bits of the memop that decode set: 01 is a byte, 10 a halfword, 11 a word.
* **Loads** (memstage.cpp:131-156). The address is already in result, because execute's ALU computed rs1 + imm (Part V, Category D). The address is translated, the value is read through MemSystem::read(), and the loaded value replaces result so writeback and forwarding see it.
* **Sign extension** (memstage.cpp:140-151). funct3 chooses the form: LB uses signExtend(value, 7), LH uses signExtend(value, 15), and LW, LBU and LHU are already zero extended because the bytes were put together as unsigned (memsys.cpp:308-316). This uses the signExtend() from Part I.
* **Stores** (memstage.cpp:158-168). The value comes from disp, which decode filled and execute forwarded. Only the low width bytes are written. MemSystem::writeLocked() splits the value into bytes, lowest byte first (little endian) (memsys.cpp:319-325).
* **Unaligned access.** Loads and stores work at any alignment. A request that spans several cache blocks is handled one block at a time (memsys.cpp:232-253), so an unaligned word across a block boundary reads and writes the right bytes.
* **AMO, LR and SC** (memstage.cpp:170-205). funct5 is taken from the instruction (memstage.cpp:172) and amoOpFromFunct5() maps it to the nine AMO operations (memstage.cpp:29-61). The address is in left and the operand in right. The address must be 4-byte aligned, otherwise it is an access fault (LR as a load fault, SC and AMO as a store fault) (memstage.cpp:186-190). LR returns the loaded word, SC returns 0 on success and 1 on failure, and an AMO returns the old memory value (memstage.cpp:196-204). The read-modify-write is Memory::atomicRMW() (memory.cpp), which does the read, the arithmetic and the write under the RAM lock.
* **Bounds.** After translation, the physical address must lie inside RAM or the access is an access fault (memsys.cpp:118-125). A fault never reads or writes memory: fault() turns the instruction into a bubble that keeps its pc (memstage.cpp:66-71), and falling_edge() parks the HART and publishes a bubble (memstage.cpp:208-215).
* **Load-use hazard.** Loads, AMOs, LR and SC produce their register value here, not in execute, so decode treats all of them as load-use producers (decode.cpp:427-436, with CTRL_AMO set at decode.cpp:423-425).

---

## Category C — Cache Hierarchy and Lookup (3.0 pts)

**Justification:** MemSystem builds the hierarchy from the configuration (memsys.cpp:26-41). -cL decides how many levels exist. L1 and L2 are one cache per HART (private) and L3 is one cache shared by all HARTs. With -cL 0 no cache exists and every access goes straight to RAM. Every level has its own type, size, block size, write policy and eviction policy, and the block sizes may differ between levels (for example a 64 byte L1 block over a 16 byte L2 block).

**Lookup.** Cache::lookup() (cache.cpp:97-109) finds the set an address maps to and compares the tag of every way in that set. The set is (address / block size) mod the number of sets (cache.cpp:81-83) and the tag is the rest (cache.cpp:85-87). A hit needs a valid line with a matching tag. It counts a hit or a miss. peek() (cache.cpp:112-126) does the same search without counting anything or changing any bookkeeping, which snoops and flushes need.

**Walking the levels.** readLevel() (memsys.cpp:224-254) is recursive. For each block-sized chunk of the request, a hit copies the bytes out of the line, and a miss counts one miss and calls fillFromBelow() (memsys.cpp:173-218). That function reads the whole block from the next level down, which is another readLevel() call that may miss again. The recursion ends when the level number passes the last cache, which means RAM (memsys.cpp:226-229). A miss therefore goes L1, L2, L3, RAM, as the write-up describes.

**Real data.** Each CacheLine holds its own copy of the block's bytes (cache.hpp:33-44), so a cache can really hold data that RAM does not have yet. Reads return the bytes from the line, not from RAM.

**Latency.** Every level whose tag lookup misses adds one stall cycle. misses is incremented once per failed lookup (memsys.cpp:245) and is passed up to MemStage, which turns it into stall cycles (Category H). Missing in all three levels is three cycles, hitting in L1 is zero, and hitting in L3 is two.

**Blocks past the end of RAM.** If the RAM size is not a multiple of a block size, the part of a block past the end of RAM reads as zero and is dropped on a write (memsys.cpp:149-170).

---

## Category D — Associativity and Eviction (2.5 pts)

**Justification:** The type string is parsed once in the Cache constructor (cache.cpp:43-61). dm is one way (cache.cpp:44-46). fa makes every block a way of the one set, so it has one set and the tag is the block number (cache.cpp:47-49). sa,n is 2^n ways (cache.cpp:50-58), where n must be 0 to 16. The number of blocks has to be divisible by the number of ways, or the constructor throws (cache.cpp:63-67). The sets are then totalBlocks / ways (cache.cpp:67), and set s owns lines[s * ways] to lines[s * ways + ways - 1]. This gives direct mapped, any set-associative cache, and fully associative from one lookup routine.

**Eviction.** Cache::fill() (cache.cpp:150-205) installs a block and chooses the victim:

1. An empty (invalid) way in the set is always used first (cache.cpp:154-161).
2. If the set is full, the policy picks the victim (cache.cpp:164-186):
   * **FIFO** evicts the line with the smallest insertOrder, the oldest fill (cache.cpp:170-172). Hits do not change it.
   * **LRU** evicts the line with the smallest lastUse (cache.cpp:173-175). touch() sets lastUse on every hit (cache.cpp:144-148).
   * **LFU** evicts the line with the smallest useCount, and the older fill breaks a tie (cache.cpp:176-180). touch() increments useCount on every hit.
3. If the victim was dirty, fill() hands its address and data back in an Eviction so the caller can write it down (cache.cpp:188-193). A clean victim is just dropped.
4. The new line gets fresh bookkeeping: insertOrder, lastUse and useCount are reset (cache.cpp:195-203).

The cache only knows its own lines. Writing the victim down is MemSystem's job (memsys.cpp:211-216).

---

## Category E — Write Policies (2.0 pts)

**Justification:** The policy of each level is -cW1/2/3 (wt or wb), stored in the Cache (cache.cpp:23-30). writeLevel() (memsys.cpp:258-303) follows it one block-sized chunk at a time.

| Case                              | What happens                                                                                          | Code                    |
| --------------------------------- | ----------------------------------------------------------------------------------------------------- | ----------------------- |
| Write-back, hit                   | The line is updated and marked dirty. The level below is not touched.                                 | memsys.cpp:276-279      |
| Write-through, hit                | The line is updated and the same bytes are written to the level below right away. The line is never dirty. | memsys.cpp:280-284 |
| Write-back, miss                  | Write-allocate: the block is brought in first (fillFromBelow), then written and marked dirty.         | memsys.cpp:287-291      |
| Write-through, miss               | No-write-allocate: the block is not brought in. The write goes straight to the level below.           | memsys.cpp:292-296      |

The write-up leaves the allocate choice open but says it has to be consistent. A write-back level is always write-allocate and a write-through level is always no-write-allocate, so the pairing is the same for every level and is documented in memsys.hpp.

**Dirty data reaches RAM** when a dirty line is evicted (memsys.cpp:211-216, a victim write-back, which is not a demand lookup, so it is not charged stall cycles) or when flushAll() is called (memsys.cpp:468-490). flushAll() writes L1 first, then L2, then L3, so the newest copy of every byte is the last one written. Levels can mix policies, for example write-back L1 over a write-through L3, and every mix was tested.

---

## Category F — Cache Coherency, MESI (3.5 pts)

**Justification:** Coherency is for the private L1 and L2 caches. Each line carries a state (cache.hpp:22-29): Invalid, Shared (clean, others may have it), Exclusive (clean, nobody else has it), Modified (this cache owns it and may be newer than below). -cC picks the mode (memsys.cpp:14-24). coherent() turns it all off when there is one HART, no cache, or -cC none (memsys.hpp:103).

**Reads.** On a private miss, fillFromBelow() first calls snoopRead() (memsys.cpp:188-193). For every other HART it has to visit (targets(), below), snoopRead() writes back any dirty copy of the block and drops all copies to Shared (memsys.cpp:615-631). It returns true if any other copy existed. The new line is Shared in that case and Exclusive otherwise (memsys.cpp:202-204).

**Writes.** writeLocked() (memsys.cpp:319-350) asks ownsExclusively() (memsys.cpp:655-680). If the writer already has every touched L1 block as Exclusive or Modified (and no Shared L2 copy), it skips the bus. This is the silent Exclusive to Modified upgrade. Otherwise snoopInvalidate() writes back any dirty copy in the other HARTs and invalidates every copy (memsys.cpp:636-652). The write is then done, and markModified() makes the writer's lines Modified (memsys.cpp:684-692).

**Whole lines.** MESI state belongs to a whole line, not to the bytes written. The invalidate range is widened from the stored bytes to the edges of the writer's own L1 and L2 blocks (memsys.cpp:330-343). Without this, another HART could keep a Shared copy of the rest of a large line, and a later fill would write stale data over newer data in RAM. A randomized four-HART test found this, and the widening fixed it.

**Snoop and directory** differ only in whom they contact. targets() (memsys.cpp:513-546) returns every other HART for snoop. For dir it ORs the sharer bitmasks of the granules in the range (a granule is the smallest private block) and returns only those HARTs. dirAdd() records a HART when it fills a line (memsys.cpp:503-509, called at memsys.cpp:207-209). The directory is a conservative superset (a HART is never removed), so it can contact too many HARTs but never too few. The counters in CoherenceStats (memsys.hpp:202-209) show the difference: snoopsSent is every other HART for snoop and only sharers for dir. Both are serialized by the single bus lock.

**Atomicity.**
* **AMO** (memsys.cpp:373-384): flushInvalidate() (memsys.cpp:429-463) writes every HART's dirty copy down through the levels (not straight to RAM, so no older copy of neighbouring bytes is left behind), writes dirty L3 lines to RAM, and drops every overlapping copy in every cache. Then Memory::atomicRMW() runs under the RAM lock.
* **LR and SC** (memsys.cpp:387-417): a reservation is a valid flag and a word address per HART. SC succeeds only if its own reservation is valid for that address, and always consumes it. Any write that overlaps a reserved word, from any HART, clears the reservation (memsys.cpp:76-86, called from write(), amo() and SC).

**Locking.** The locks are taken outer to inner and never the reverse (memsys.hpp:37-38): Mmu lock, then reservation lock (memsys.cpp, resMutex), then bus lock (busMutex, which guards L1, L2, L3 and the directory), then the RAM lock inside Memory. With one fixed order, two threads can never wait on each other. SC holds the reservation lock for the whole check, write and invalidate (memsys.cpp:401-417), so a store from another HART can never slip in between the check and the write.

**Testing.** MESI state transitions were checked one by one. With -cC none, a stale read was shown to happen (as expected). Dir contacted fewer HARTs than snoop on the same traffic. A randomized four-HART test over 72 configurations always agreed with a plain shared byte array. Threaded tests (four threads each adding 20000 times with AMO, an LR/SC retry loop, and false sharing of neighbouring bytes) gave exact results and ran clean under AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer.

---

## Category G — MMU and TLB, SV32 (3.5 pts)

**Justification:** There is one Mmu per HART (mmu.hpp:67-123) because each HART has its own SATP. Fetch and the memory stage both call Mmu::translate(), so it has a mutex (mmu.hpp, taken before the bus lock). MemSystem::translate() (memsys.cpp:96-127) wraps it for data accesses and maps the result to the right park reason for a load or a store (memsys.cpp:106-113). Fetch calls it with AccessType::Fetch (fetch.cpp:13-23).

**SATP first** (mmu.cpp:154-173). Every translation reads SATP. MODE (bit 31) = 0 is BARE, so paddr = vaddr and it costs nothing. With -mmu off, SATP is hardwired to 0 (Hart::setCSRregister), so this same check covers that switch. If SATP differs from the last value seen, the TLB is flushed, because a different SATP is a different page table (mmu.cpp:165-168).

**TLB.** findEntry() (mmu.cpp:38-53) matches a level-1 entry on the top 10 bits of the address and a level-0 entry on the top 20. Each entry stores the virtual page number, physical page number (PPN[1] for a megapage, PPN[1:0] for a 4 KiB page), level and R/W/X/U/G/A/D. A hit costs nothing (mmu.cpp:175-185). insertEntry() (mmu.cpp:56-100) uses an empty slot first and then -tlbE picks the victim: FIFO by insert order, LRU by last use, LFU by use count with oldest breaking a tie (mmu.cpp:78-86). -tlb 0 means no slots, so nothing is cached and every access walks the table (mmu.cpp:58-60 and 176).

**Walk** (mmu.cpp:187-261). A TLB miss costs one cycle plus the cache misses of the page table reads (mmu.cpp:189-191). The root is SATP.PPN << 12. The level-1 entry is read at root + VPN[1] * 4, then:

* V = 0 is a page fault (mmu.cpp:202-204, 232-234).
* W = 1 with R = 0 is a reserved encoding and a page fault (mmu.cpp:205-208, 235-238).
* If R, W or X is set at level 1, it is a 4 MiB megapage. PPN[0] (bits 19:10) must be 0 or it is a page fault (mmu.cpp:214-223).
* Otherwise it points to the level-0 table. That entry is read at (PPN << 12) + VPN[0] * 4. It must be valid and must be a leaf, because there is no level after 0 (mmu.cpp:224-247).
* A page table that lies outside RAM is an access fault (mmu.cpp:199-201 and 229-231).

**Permissions and the final address** (finish(), mmu.cpp:118-143). Fetch needs X, a load needs R, and a store (or AMO) needs W, otherwise it is a page fault. The physical address is PPN[1] with the 22-bit offset for a megapage, or PPN[1:0] with the 12-bit offset. Physical addresses are 34 bits, so anything above 32 bits is an access fault, and MemSystem::translate() then also checks the address against the size of RAM (memsys.cpp:122-125).

**Page tables go through the caches.** The walker reads PTEs with MemSystem::readPte() (memsys.cpp:136-142, reached through the PageTableReader interface in mmu.hpp), so it sees page table stores that are still sitting in a write-back cache. Without a reader attached it reads RAM directly (mmu.cpp:104-115).

**SFENCE.VMA** is handled in the memory stage (memstage.cpp:110-117). With rs1 = x0 the whole TLB is flushed, otherwise only the entry for the page of rs1. It does nothing if the TLB is off (mmu.cpp:263-280).

**Testing.** Hand-built tables covered the walk, megapages, a misaligned megapage, W-without-R, a TLB hit, every eviction policy, the SATP flush, SFENCE.VMA, -tlb 0, -mmu off and every fault type. The TA's mmu.elf was also run through the whole pipeline with a mock CSR write standing in for the writeback stage. It turned SV32 on (SATP = 0x99000086), its virtual stores landed on exactly the physical pages its mapping specifies (virtual 0xdeadbee0 on to physical 0x16ee0, then 0x26000), and it ended in a load page fault when it read past its two mapped pages. The results were identical with the TLB off, a 2-entry LFU TLB, and a 4-entry FIFO TLB.

---

## Category H — Structural Stalls (2.0 pts)

**Justification:** A memory access can take several cycles, so the stage has to hold the pipeline without dropping or repeating an instruction. It is split across four places.

* **Counting (memstage).** The access is done in full on the first cycle. finishAccess() (memstage.cpp:76-83) looks at the number of levels that missed. If it is more than 0, the stage becomes busy, remembers how many cycles are left (stallLeft = misses), saves the finished instruction, and raises stallThisCycle. So an L3 hit (two misses) stalls two extra cycles.
* **Waiting (memstage).** While busy, rising_edge() counts down and does not look at the input again (memstage.cpp:95-104). This is what stops the held instruction from being executed twice. After the last stall cycle the saved instruction is released once with the result it already has.
* **The latch (memstage).** On a stall cycle falling_edge() publishes a bubble to MEM/WB, so writeback does nothing (memstage.cpp:217-221). The instruction finishes after the wait.
* **Freezing the earlier stages (driver).** stalled() is read between the rising and falling edge (memstage.hpp:64-66). The driver passes it as hold to decode (decode.cpp:539-543) and execute (execute.cpp, falling_edge), and as a stall to fetch (fetch.cpp:158-161). The EX/MEM latch is therefore still holding the same instruction next cycle, and the PC and the IF/ID latch do not move.
* **Forwarded operands survive the stall.** While execute is held, the values it got from forwarding would otherwise be lost, because MEM/WB has moved on by the second cycle. falling_edge(hold) therefore pins the forwarded operands, and the next rising_edge() uses them as the starting values (execute.cpp, pinned, pinLeft, pinRight, pinDisp). A store right after a missing load faulted before this fix.

**Priority.** A fault beats a stall, and both beat a branch redirect from execute, because an instruction that is held or faulted has not really executed yet. In main.cpp, redirect is execute.redirecting() && !memFault && !memStall, and a fault squashes fetch, decode and execute and sets the PC to faultPC() (the Part VI block of main.cpp).

**Cost of the other mechanisms.** A TLB miss and the page-walk cache misses are added to the same miss count, so translation stalls like a cache miss (memsys.cpp:116). An AMO costs one cycle per cache level (memsys.cpp:381-382). Victim write-backs are not charged (memsys.cpp:211-216).

---

## Known limitations and probably future fixes
* Instruction fetch bypasses the data caches and does not stall for a page walk. The walk cost of an instruction fetch is not charged.
* One bus lock serializes all cache traffic, including in dir mode. Dir only narrows which HARTs are contacted.
* The directory is a superset and never shrinks.
* -cC none leaves multi-HART caches incoherent on purpose.
* Time spent waiting for a lock is not modeled as a pipeline stall.
* CSR writes and ECALL are done in writeback, which does not exist yet, so the Part VI demo runs with the MMU off. 
* The accessed and dirty bits of a PTE are read into the TLB entry but are not checked or updated.