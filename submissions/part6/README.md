# README.6.md

## File locations
In this document, /project means the directory that holds main.cpp and the makefile.

| File                       | Location                                      |
| -------------------------- | --------------------------------------------- |
| main.cpp                   | /project/main.cpp                             |
| memstage.hpp / .cpp        | /project/memstage/                            |
| memsys.hpp / .cpp          | /project/memstage/                            |
| cache.hpp / .cpp           | /project/memstage/                            |
| mmu.hpp / .cpp             | /project/memstage/                            |
| execute.hpp / .cpp         | /project/execute/                             |
| decode.hpp / .cpp          | /project/decode/                              |
| pipeline.hpp               | /project/pipeline/pipeline.hpp                |
| hazard.hpp                 | /project/pipeline/hazard.hpp                  |
| fetch.hpp / .cpp           | /project/fetch/                               |
| branchpredictor.hpp / .cpp | /project/branchpredictor/                     |
| registers.hpp / .cpp       | /project/registers/                           |
| memory.hpp / .cpp          | /project/memory/                              |
| elf_loader.hpp / .cpp      | /project/elf/                                 |
| config.hpp / .cpp          | /project/config/                              |
| sign_extend.hpp            | /project/sign_extend.hpp                      |
| makefile                   | /project/makefile                             |

## What is new in Part VI
Part VI adds the memory stage. All of the new code lives in /project/memstage/, split into four pairs of files so that each one has one job.

| File                | Job                                                                                                  |
| ------------------- | ---------------------------------------------------------------------------------------------------- |
| memstage.hpp / .cpp | The pipeline stage. It decodes what the instruction wants (load, store, AMO, LR, SC, SFENCE.VMA), asks the memory system for it, applies load sign extension, and turns cache misses into stall cycles. |
| memsys.hpp / .cpp   | The "memory seam". Every data access of every HART goes through it: translate, bounds check, L1, L2, L3, RAM. It also owns the coherency logic (MESI) and the LR/SC reservations. |
| cache.hpp / .cpp    | One cache level. It only knows its own lines: lookup, fill, eviction policy. It knows nothing about other levels. |
| mmu.hpp / .cpp      | One MMU per HART: SV32 page-table walk, TLB, SFENCE.VMA.                                             |

The memory stage never touches a cache or RAM directly. The path of one load is

    MemStage -> MemSystem::translate (Mmu) -> MemSystem::read -> L1 -> L2 -> L3 -> Memory

## Changes to earlier parts
- **pipeline/pipeline.hpp** has a new flag, CTRL_AMO (1 << 5). Decode sets it for opcode 0x2F, so the memory stage can tell an AMO, LR or SC from a normal instruction without reading the opcode again.
- **registers/registers.hpp** has four new ParkReason values: LoadAccessFault, StoreAccessFault, LoadPageFault, StorePageFault. (Part III already had the instruction ones.)
- **decode/decode.cpp and decode.hpp**
  - rising_edge() sets CTRL_AMO (decode.cpp:423-425).
  - The load-use hazard check now also fires when the instruction in execute is an AMO, LR or SC, because their register result is produced in the memory stage just like a load's (decode.cpp:427-436).
  - falling_edge(squash, hold) has a new hold input. When the memory stage stalls, decode keeps its latch as it is (decode.cpp:539-543).
- **execute/execute.cpp and execute.hpp**
  - falling_edge(hold, squash) has two new inputs. squash turns the EX/MEM latch into a bubble when the memory stage faults. hold keeps the latch while the memory stage stalls.
  - While held, execute remembers (pins) the operands it got from forwarding. Without this, a value that was forwarded from MEM/WB on the first cycle would be gone on the second cycle of a stall, because MEM/WB has moved on. This was a real bug: a store right after a stall used a stale base register and faulted. See the Notes.
- **fetch/fetch.cpp and fetch.hpp**
  - The constructor takes an Mmu&. fetchWord() translates the pc through the MMU before it reads RAM (fetch.cpp:13-39). A failed translation parks the HART with InstrPageFault or InstrAccessFault.
- **memory/memory.cpp and memory.hpp** gained the pieces the memory system needs: inBounds(), readLE()/writeLE(), readBlock()/writeBlock(), atomicRMW() with the AmoOp enum, and a mutex around RAM.
- **makefile** now also compiles memstage/memstage.cpp, memstage/memsys.cpp, memstage/cache.cpp and memstage/mmu.cpp.
- **main.cpp** now has a Part VI block. It builds a MemSystem, an Mmu, and a MemStage and runs fetch, decode, execute and memory together for 200 cycles.
- The ELF loader, configuration, and branch predictor files are unchanged.

## Requirements
- g++ with C++23 support

## Build
From the project root (the directory that holds main.cpp and the makefile):

    make

Or compile manually with:

    g++ -std=c++23 -Wall -Wextra main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp elf/elf_loader.cpp fetch/fetch.cpp branchpredictor/branchpredictor.cpp decode/decode.cpp execute/execute.cpp memstage/memstage.cpp memstage/memsys.cpp memstage/cache.cpp memstage/mmu.cpp -o vm

This produces an executable named `vm`. 

## Run
    ./vm -i path/to/stdio.elf

The Part VI demo runs after the earlier demos. It prints every load, store and atomic when it reaches the MEM/WB latch (cycle, instruction word, pc, result, rd), then the number of memory stall cycles, and the hit and miss counts of every cache level of HART 0.

### Options used by Part VI

| Option          | Meaning                                                              |
| --------------- | -------------------------------------------------------------------- |
| -cL n           | number of cache levels, 0 to 3 (0 means no cache at all)             |
| -c1 / -c2 / -c3 | cache type of that level: dm, fa, or sa,n (2^n ways)                 |
| -cS1/2/3        | cache size of that level in bytes                                    |
| -cB1/2/3        | block size of that level as an exponent (block = 2^n bytes)          |
| -cW1/2/3        | write policy of that level: wt or wb                                 |
| -cE1/2/3        | eviction policy of that level: fifo, lru or lfu                      |
| -cC             | coherency: none, snoop or dir                                        |
| -tlb n          | TLB entries (0 turns the TLB off, every access walks the page table) |
| -tlbE p         | TLB eviction policy: fifo, lru or lfu                                |
| -mmu on/off     | off hardwires SATP to 0, so addresses are never translated           |

A bad cache setting (for example a size that is not a multiple of the block size) throws from the Cache constructor and main.cpp reports it and exits before the Part VI demo runs.

## Clean
    make clean

This removes the object files, dependency files, and the vm executable.

## Notes
These are design decisions where the write-up leaves a gap. Each one is deliberate.

### Memory stage
- **Where the address comes from.** Execute's ALU already added rs1 and the immediate, so the effective address arrives in result. For a store, the value to write is in disp. For an AMO, LR or SC, execute forwards rs1 into left and rs2 into right.
- **Load results.** The loaded value overwrites result on the instruction. LB and LH are sign extended with the Part I signExtend(); LW, LBU and LHU are already zero extended.
- **Unaligned loads and stores** are allowed and work for any alignment, including across cache blocks. AMO, LR and SC must be 4-byte aligned. A misaligned one is an access fault (LR faults as a load, SC and AMO as a store).
- **Faults.** A fault never touches memory or a register. The instruction becomes a bubble, the HART parks on the falling edge, and faulted() tells the driver to squash everything younger. The pc is left on the faulting instruction. A fault wins over a stall, and both win over a branch redirect from execute.
- **Page fault vs access fault.** A page fault means the page table said no (invalid entry, no leaf by level 0, missing R/W/X, reserved encoding, misaligned megapage). An access fault means a physical address, or a page table, lies outside RAM.

### Stalls
- **One cycle per miss.** Every cache level whose tag lookup misses adds one stall cycle, so L1 -> L2 -> L3 -> RAM costs three. A hit anywhere ends the walk. The count of misses comes back through an out-parameter and the stage holds the instruction for that many cycles.
- **How a stall works.** The EX/MEM latch is held, so the same instruction is presented again. The stage already did the access on the first cycle and keeps the finished instruction, so after the wait it is released once, with its result. Nothing is dropped and nothing is done twice. MEM/WB gets a bubble while stalled. The driver freezes fetch, decode and execute (the hold inputs described above).
- **Write-backs of evicted lines are not charged.** The CPU did not ask for that data. Only demand lookups cost cycles.
- **AMOs** go all the way to RAM, so they cost one cycle for every cache level that exists.
- **Page walks.** A TLB miss costs one cycle plus the cache misses of the page table reads. A TLB hit costs nothing. Fetch has no stall input, so the walk cost of an instruction fetch is not charged (data accesses are).

### Caches
- **Real data.** Cache lines hold the actual bytes. A write-back cache really can hold data that RAM does not have yet, and dirty lines are only written down on eviction or by flushAll().
- **Geometry.** set = (address / block size) mod number of sets, tag = the rest. Direct mapped is one way, fully associative is one set, set associative is 2^n ways. Each level can have its own block size, even a larger L1 block than L2 block. A request that spans several blocks of a level is handled one block at a time.
- **Eviction.** An invalid way is always used first. FIFO evicts the oldest fill. LRU evicts the least recently used. LFU evicts the fewest uses, and the oldest fill breaks a tie. FIFO ignores hits on purpose.
- **Write policy.** A write-back level is write-allocate and a write-through level is no-write-allocate. They are always paired, so the choice is the same everywhere.
- **Instruction fetch bypasses the data caches** and reads RAM directly. A program therefore cannot run code that it has only written into a write-back cache.

### Coherency
- **MESI** lives on the private L1 and L2 lines. A read miss makes other HARTs write back dirty copies and drop to Shared, and the new line is Shared if any copy exists, otherwise Exclusive. A store that does not already own the line (Exclusive or Modified) invalidates every other copy first and leaves the writer Modified. Exclusive to Modified is silent.
- **Whole lines.** MESI state belongs to a whole line, so a store invalidates everything that the writer's own L1 and L2 lines cover, not only the bytes written. Missing this was a bug found by randomized testing.
- **snoop vs dir.** Snoop contacts every other HART on every transaction. Dir keeps a directory (granule number to a bitmask of HARTs) and only contacts the HARTs listed. The directory is a conservative superset: a HART is added on every fill and never removed, so it can contact too many HARTs but never too few. The coherence counters (snoopsSent and so on) show the difference.
- **none** turns coherency off on purpose. Caches of different HARTs can then disagree.
- **Atomics.** An AMO is done at RAM. Every cached copy of the word is first written back through the levels and dropped, then Memory::atomicRMW does the read-modify-write under the RAM lock. LR records a reservation (a word address per HART). SC only writes if that reservation is still valid, and always consumes it. Any write that overlaps a reserved word, from any HART, clears the reservation.

### Locks
Locks are always taken outer to inner, never the reverse, so two threads can never wait on each other:

    Mmu lock -> reservation lock -> bus lock (guards L1, L2, L3 and the directory) -> RAM lock (inside Memory)

The Mmu lock comes first because the page walker reads page table entries through the caches. The RAM lock is always last. There is one bus lock for all coherence traffic, including dir mode.

### MMU and TLB
- **SATP first.** Every translation reads SATP. MODE (bit 31) = 0 is BARE, so the address is used as is. With -mmu off, SATP is hardwired to 0, so this covers that switch too.
- **SV32 walk.** Two levels (10, 10 and 12 bits). A level-1 leaf is a 4 MiB megapage and must have PPN[0] = 0. There must be a leaf by level 0. W = 1 with R = 0 is reserved and always a page fault. Fetch needs X, a load needs R, and a store needs W. The A and D bits are not checked.
- **TLB.** Entries hold the virtual page number, physical page number, level and permissions. A level-1 entry matches on 10 bits and a level-0 entry on 20. An empty slot is used first and then -tlbE picks the victim. The TLB is flushed whenever SATP changes. SFENCE.VMA with rs1 = x0 flushes everything, otherwise only the page of rs1, and does nothing when the TLB is off.
- **-tlb 0** turns the TLB off: every access walks the table.

### Known limitations and potential future fixes
- Instruction fetch does not go through the data caches and does not stall for a page walk.
- One bus lock serializes all cache traffic. Dir mode only narrows who is contacted.
- The directory never shrinks.
- With -cC none, a multi-HART program can read stale data. This is what the option means.
- Time spent waiting for a lock is not modeled as a pipeline stall.
- CSR writes (including SATP) and ECALL happen in the writeback stage, which does not exist yet. main.cpp keeps a mock writeback that only writes rd, so the Part VI demo does not turn the MMU on. The MMU was run with a mock CSR write during development (see below).