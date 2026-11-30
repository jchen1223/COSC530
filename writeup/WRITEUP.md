
Introduction

    Introduction. You will be writing a virtual machine to emulate the RISCV32IMA instruction set architecture (ISA). The RISCV32IMA(Zicsr)(Zicntr) specification means:

        RV32. It’s going to be the RISCV, 32-bit instruction specification.

            Register Size. The integer registers are prefixed with an x and are 32 bits wide. The program counter is also 32 bits wide.

        RV32I. It’s going to include all integer instructions.

        RV32M. It’s going to include multiplication and division instructions.

        RV32A. It’s going to include atomic memory operation (AMO) instructions.

            Alias. RV32A implies two extensions: (1) Zaamo and (2) Zalrsc.

            Zaamo. You will implement atomic instructions: amoswap, amoadd, amoand, amoor, amoxor, amomax[u], amomin[u].

            Zalrsc. You will implement Load-Reserved and Store-Conditional LR and SC.

            You do not need to implement any other atomic instructions.

        Zicsr. It’s going to include some control and status registers (CSR), but you will need all six (6) CSR instructions (csrrw, csrrs, csrrc, csrrwi, csrrsi, and csrrci).

        Zicntr. It’s going to support base counters and timers.

        Instructions Reference. See RISC-V Reference Manuals for the RISC-V reference manuals.

    VM Process. Your virtual machine will read an ELF file then fetch, decode, execute, go to memory, and write the result of each instruction.

        Multithreaded Pipeline. Each one of the five stages of the pipeline will be in its own thread.

	
Pedagogical Training

Many things in this project are for pedagogical (academic) reasons. I want to give you a robust project you can be proud that you built. However, I don’t want complexities to get in the way of learning how the subsystems in computer architecture function.

Just note that this project is designed to train you, and it is not designed to give you a fully ISA-compliant virtual machine (aka a "spike" machine).
	
Cheating Policy

    Be mindful of the cheating/plagiarism policy.

Grading

Your code is checkpointed in all seven stages is to avoid cumulative and catastrophic design failure. That is, something that doesn’t work in stage 1 won’t carry into stage 2, 3, and so forth.

However, note that your final submission is the entire machine, and it will be graded on how closely you matched the specification and correctness.
	

You must fully document your code through inline and block comments. Each function of your code must be explained fully in your comments.

You will be required to justify your submission and self-assess on Canvas. You will be required to defend your code against the rubric. See Submission Rubric for details on what will be required.

IF YOU DO NOT HAVE A RUBRIC.X.md in your submission, your submission will be heavily penalized!
Languages

    Pick Your Language. You may write your project in one of the following languages.

        Other languages. Do NOT use any other languages than the ones listed below unless first approved by the instructor.

        Switching. You may switch languages between parts. However, your final submission is the entire project combined, and it must work combined. So, if you decide to switch languages, you must rewrite previous parts NOT in that language!

            Recommendation. Stick with the language you use for your first submission (part I).

        Multiple Build Files. You must split your project into several files.

    Multithreading. Your project must be multi-threaded.

    Dependencies. Your project must NOT have any external dependencies.

    Architectural Sizes. You must use architecture agnostic data sizes. Most newer languages already have these, but for C++, DO NOT use types whose size depends on the architecture, such as int or long.

        Standard Sizes. Use the standard integers that encode the size in the type, such as uint32_t and int16_t in C++ or u32 and i16 in Rust.

            VM Languages. C# and Java’s data types and sizes are strictly defined in the language, and their sizes do not depend on host architecture.

Table 1. Accepted Languages Language 	Version 	Extension(s)

C++
	

up to 2023
	

.cpp, .hpp

C#
	

up to .NET 10
	

.cs

Java
	

up to Java 26
	

.java

Rust
	

2024 edition
	

.rs
	Every accepted language ships a standard threading and synchronization library that is sufficient for this project (C++ <thread>/<mutex>/<barrier>, C# System.Threading, Java java.util.concurrent, Rust std::thread/std::sync). Because no external dependencies are allowed, plan to build the multithreaded pipeline on top of these standard primitives only. See Multithreading and Locking.
	Pick the language with which you are comfortable. The GTA/instructor will not necessarily diagnose or debug your code; that’s your job. Instead, our support will be for the machine itself, the RISC-V specification, and specific optimizations (e.g., branch predictor, etc).
RISC-V Reference Manuals

    RISC-V Manual. You will need the RISC-V specification linked here: https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html particularly the following chapters:

        Base Integer Instruction Set. https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html#rv32

        "M" Extension. https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html#ext:m

        "A" Extension. https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html#za

        "Zicsr" Extension. https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html#ext:zicsr

        "Zicntr" Extension. https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html#ext:zicntr

        SFENCE.VMA Instruction. https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html#_supervisor_instructions

        Instruction Set Listings. https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html#rv32-64g

    RISC-V Assembly Manual. It might be helpful for the register file and other things for the assembly manual linked here: https://web.eecs.utk.edu/~smarz1/docs/riscv-asm.html

Part I: Machine

    Submit File. Write your machine core code (e.g., class) in its own source code file(s). You may split up your project into multiple files, but when you defend your code against the syllabus, you must be very specific about what file or set of files each rubric item matches.

    Virtual Machine. Your virtual machine will have the components of a tiny computer including the register file, RAM, and the ALU core unit. It will also break out the pipeline stages.

    Multiple HARTs. Your machine may be configured to support multiple HARTs. In this case, cache coherency is not a requirement since the level 3 cache may be shared. See Multi-HART Bootstrapping for more information.

        e_entry. All HARTs will have their program counter (PC) set to e_entry. In ELF e_entry is a virtual address, but it is up to the starting code (my library) to get the MMU turned on.

            Starting Code. The starting code is responsible for reading mhartid and parking HARTs it cannot yet control. This means that if you use the tests that I produced, the csrrw and mhartid CSR must be functional.

        SATP. The SATP register starts cleared to 0.

        Parking. Parked HARTs (i.e., stopped HARTs) will still stage the HART barrier, but the PC will be frozen, and the fetch will always fetch a NOP (addi zero, zero, 0 or 0x00000013).

            Cache Coherency. A dormant HART generates no bus traffic, but its caches are legal MESI participants the moment it starts.

    Specifications. Your virtual machine will have the following specifications.

        RV32IMA(Zicsr)(Zicntr)

        32, 32-bit registers (x0 - x31)

        Hardware multiply and divide instructions

        Atomic memory operation (AMO) instructions

        CSRs and CSR instructions (Zicsr)

        Program counter register (one per HART)

        Random Access Memory

            RAM will contain all four ELF sections: (.text, .rodata, .data, .bss)

            RAM will contain your heap and your stack.

        Per-HART Counters (Zicntr)

            64-bit UNIX time

            64-bit cycle counter

            64-bit instruction counter

        Cache

        Branch prediction

        Five stage execution pipeline (fetch, decode, execute, memory, writeback)

            The output of each pipeline stage will be stored in an intermediate register.

        System call handlers

            The system call handlers will be in the writeback stage.

        SV32 Memory Management Unit (MMU)

            SATP CSR

            Virtual memory (SV32, MODE=1)

Machine Memory

    Initial Memory. Allocate memory for your machine. The amount of memory will be specified by the mem configuration key.

        Initial Value. The initial memory will be left uninitialized. Do not put values into memory until the ELF part.

    Memory Addresses. The physical memory address will be the index into this allocation.

        Example. Memory address 0 is at the very beginning of the allocation. Memory address 0x1F starts at index 31.

    Program Memory. The second step is to read the ELF file into the machine’s memory which you will do in the next part.

    Virtual Memory. ALL memory accesses will first check the SATP register, including instruction fetches, loads, and stores. If SATP.MODE=0, then the memory address is untranslated. Otherwise, if SATP.MODE=1, your MMU must translate the virtual address into the physical address. Recall physical addresses are the indices into the RAM allocation array.

        Translation Lookaside Buffer. You will be implementing a translation lookaside buffer (TLB). The SATP register must be checked before the TLB is accessed to make sure SATP.MODE=0.

            Eviction Policy. You will use the least-recently used (LRU) eviction policy for the TLB.

            Table Rows. The TLB rows will contain five parts: the physical page number (not the full address), the virtual page number (not the full address), the page size as a leaf level (e.g., 1 = 4MiB, 22 bits, and 0 = 4KiB, 12 bits), the access bits R, W, X, U, G, A, and D, and finally, a field to support the eviction policy (i.e., FIFO position, hit count, or global timer count).

            Physical Page Numbers. A physical address is always 34 bits, but you will only store the page number. For a leaf at level 1, you will store only the upper 12 bits (PPN[1]). For a leaf at level 0, you will store the upper 22 bits (PPN[1:0]). The last 12 bits of the physical address is never stored.

            Virtual Page Numbers. The virtual address is always 32 bits, but just like the physical address, you will only store the page number. For a leaf at level 1, you will store only the upper 10 bits (VPN[1]), and for a leaf at level 0, you will store the upper 20 bits (VPN[1:0]). The last 12 bits of the virtual address is never stored.

        Access Faults. Always check the bounds of RAM before giving a physical address. Any out-of-bounds physical addresses will cause an access fault. Access faults will immediately park the HART and the status can be read via the hart_status system call. The HART can be restarted using the start_hart system call.

        Page Faults. The MMU can trigger one of three page faults: (1) Store/AMO page fault, (2) Load page fault, and (3) Instruction page fault for STORE or atomic memory operations, LOAD, and instruction fetches, respectively. Page faults will be handled just like access faults. This means the faulting HART will park, and the reason can be queried via the hart_status system call.

            Causes. The MMU will page fault for the following reasons: (1) a page table entry’s Valid bit (index 0) is cleared to 0, (2) there is not a leaf by level 0, or (3) the R, W, or X bit is cleared for a load, store, or instruction fetch, respectively.

Registers

    Integer Registers. There are thirty-two (32) integer registers in RISC-V.

        Register File. The integer registers are per-HART, meaning every HART in your machine will have the same number and type of registers.

        Read/Write API. You will need a read/write API to support the registers.

            Zero Register (x0). The first register at index 0 is the zero register. Any reads from this register always gives 0. Any writes to this register discards the write.

    Program Counter. You will also need to add the program counter register for each HART., Except with a jump or a branch instruction, the program counter will always add 4 after each instruction since each instruction is exactly 4 bytes.

        Initial PC. The program counter will eventually be initialized with the entry point address specified in the ELF file.

        Stack Pointer. The start code in the library will set the stack pointer. Your machine will leave it uninitialized per HART.

    Control and Status Registers. You will need to implement the CSRs in the CSR table below for each HART.

        CSR Reference. See https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html#_csr_listing for more information.

CSR 	Number 	Access 	Description

mhartid
	

0xF14
	

RO
	

Hardware thread ID (numbered 0 to num_harts - 1)

satp
	

0x180
	

RW
	

Supervisor address translation and protection (for MMU).

time
	

0xC01
	

RO
	

Lower 32 bits of the UNIX time clock.

timeh
	

0xC81
	

RO
	

Upper 32 bits of the UNIX time clock.

cycle
	

0xC00
	

RO
	

Lower 32 bits of the cycle counter for this HART.

cycleh
	

0xC80
	

RO
	

Upper 32 bits of the cycle counter for this HART.

instret
	

0xC02
	

RO
	

Lower 32 bits of the number of executed instructions for this HART.

instreth
	

0xC82
	

RO
	

Upper 32 bits of the number of executed instructions for this HART.
	

In real RISC-V, the SATP register is not active in machine mode. However, to simplify your machine, the SATP register will be active in machine mode. We will do this so that you do not have to implement multiple modes.
Register Number

    CSR Register Numbers. A CSR’s register number is NOT an index into a CSR file.

        Programming Approach. You may use if chains, switch/match statements, or some kind of map to associate the CSR number with the data.

64-bit CSRs

    Twin Registers. User software must read 64-bit CSRs using two instructions: one for the lower 32 bits and one for the upper 32 bits.

    h Register Suffix. The upper portion of these CSRs are suffixed with an h for high bits.

Read-only CSRs

    Illegal Instruction Error. Writing to a read-only CSR will trigger an illegal instruction and park the HART.

    HART Restarts. The HART can be restarted using the start_hart system call.

Cycle Counter CSR

    Cycle Counter. You will maintain a cycle counter for each HART.

    Cycle Frequency Configuration. The cycle speed is configurable frequency via the -hz switch.

    Per-HART Cycle Counter. Each HART will count the number of cycles it has executed.

    Stalled or Parked HART. When the program counter (PC) is frozen for any reason (such as a pipeline stall or the HART is parked), the cycle counter will not increase.

Time CSR

    UNIX Time. The time CSR will return the UNIX time, which is the number of seconds since January 1st, 1970.

    Per-HART. This register is still per-HART, but for the most part, they all return the same value at the same time.

Instruction Retired Counter CSR

    Fetch Cycle. When an instruction is fetched, that HART’s instruction execution (retired) counter will be increased by one (1).

    Flushed Instructions. Instructions that are flushed from the pipeline due to a branch misprediction will still count towards the cycle count for that particular HART.

Traps

    Traps. Your machine will not need to handle traps.

    Ecall Instruction. Typically, the ecall instruction traps with cause 11, but your machine will take action on ecall instead. See System Calls.

    Optional. You are free to implement traps provided you do not cause yourself trouble.

SFENCE.VMA

    Privileged Instruction. You will need to implement the sfence.vma privileged instruction, which is how software manages TLB entries.

        Operands. It takes four different forms depending on the operands, which are both integer registers.

    TLB State. If the TLB is disabled, sfence.vma silently returns without doing anything. It does NOT cause an illegal instruction.

See: RISC-V Reference Manuals
Sign Extension

    Extending the Sign Bit. Your sign extension code cannot rely on your physical machine to do it. This is because many of the immediates are not the same size as the intrinsic data types (e.g., 1, 2, 4, and 8 bytes).

        Example. For a short, the sign bit is at bit index 15, whereas for an I-type instruction, the sign bit is at bit index 11.

    Sign Extension Function. You must create a function that takes a value and the location of the sign bit. The function must extend the value to 32 bits.

        Restrictions. Your sign extension function must NOT contain:

            loops (do/while/for)

            conditionals (if/else)

Command Line Arguments

Your virtual machine must accept the following switches from the command line.
Table 2. Configuration Switches

Switch
	

Default
	

Description

-f
	

none
	

Specifies a configuration file. If this is omitted, configuration is default or set by command line arguments.

-i
	

error
	

Input ELF file. If this switch is not given, it is an error.

-o
	

-
	

Output file. If - is given, output is written to standard output (stdout).

-m
	

on
	

State of the RV32M extension. on = RV32M instructions are enabled, off = RV32M instructions cause an "Illegal instruction" if used.

-a
	

on
	

State of the RV32A extension. on = RV32A instructions are enabled, off = RV32A instructions cause an "Illegal instruction" if used.

-mem
	

1M
	

RAM size (1234567 = 1,234,567 bytes, 1K = 1 kibibyte = 1024B, 1M = 1 Mebibyte = 1,048,576 bytes). Must accept no suffix or K, M, and G for kibibyte, mebibyte, and gibibyte, respectively.

-harts
	

4
	

Specifies the number of HARTs on your virtual machine. Must be 1..=16.

-hz
	

100
	

Cycle frequency in Hertz (100 Hz = 100 times per second). May have the suffix K, M, or G for kilohertz, megahertz, and gigahertz, respectively. This controls the cycle counters and how fast the pipeline moves for each HART. Every HART has the same cycle frequency.

-cL
	

3
	

Cache levels (0 = no cache, 1 = L1 only, 2 = L1 and L2, 3 = L1, L2, and L3).

-c1
	

dm
	

Cache type for L1: dm = direct-mapped, sa,<ways exponent> = set-associative, or fa = fully-associative. Exponent is the number of ways as an exponent to 2. Example (3 = 23=8 ways)

-c2
	

sa,3
	

Cache type for L2: dm = direct-mapped, sa,<ways exponent> = set-associative, or fa = fully-associative. Exponent is the number of ways as an exponent to 2. Example (3 = 23=8 ways)

-c3
	

fa
	

Cache type for L3: dm = direct-mapped, sa,<ways exponent> = set-associative, or fa = fully-associative. Exponent is the number of ways as an exponent to 2. Example (3 = 23=8 ways)

-cS1
	

1K
	

L1 cache size in bytes. Must accept no suffix or K, M, and G for kibibyte, mebibyte, and gibibyte, respectively.

-cS2
	

2K
	

L2 cache size in bytes. Must accept no suffix or K, M, and G for kibibyte, mebibyte, and gibibyte, respectively.

-cS3
	

4K
	

L3 cache size in bytes. Must accept no suffix or K, M, and G for kibibyte, mebibyte, and gibibyte, respectively.

-cB1
	

4
	

L1 cache block size as a power of two (24=16B)

-cB2
	

5
	

L2 cache block size as a power of two (25=32B)

-cB3
	

6
	

L3 cache block size as a power of two (26=64B)

-cW1
	

wt
	

L1 cache write policy (wb = write-back or wt = write-through)

-cW2
	

wt
	

L2 cache write policy (wb = write-back or wt = write-through)

-cW3
	

wb
	

L3 cache write policy (wb = write-back or wt = write-through)

-cE1
	

fifo
	

L1 eviction policy (fifo = FIFO, lru = LRU, lfu = LFU)

-cE2
	

lru
	

L2 eviction policy (fifo = FIFO, lru = LRU, lfu = LFU)

-cE3
	

lfu
	

L3 eviction policy (fifo = FIFO, lru = LRU, lfu = LFU)

-cC
	

snoop
	

Specifies the cache coherency protocol. Can be none, snoop, or dir for no coherency, snooping coherency, and directory-based coherency, respectively. The MESI protocol will be used.

-bp
	

64
	

Number of rows in the branch predictor table. 0 disables branch prediction.

-bpD
	

0
	

Default prediction if branch address is not in the table. Can be 0 (strongly not taken), 1, 2, or 3 (strongly taken)

-mmu
	

on
	

MMU state (on = can be turned on via satp register, off = satp register hardwired to 0)

-tlb
	

8
	

Number of TLB slots. 0 disables the TLB.

-tlbE
	

lru
	

The eviction policy of the TLB (fifo = first-in, first-out, lfu = least-frequently used, or lru = least-recently used)
	These command line arguments are case-sensitive and can be specified in any order without changing their meaning.
	Any invalid switch or invalid value given to a switch must cause a fatal error.
Configuration File

    File Switch. If the user specifies the -f switch, then configuration comes from a file.

    Configuration Keys. In the file, the name of the configuration without the dash is the key and the value is separated by a space. The configuration file does not need to specify all configuration keys, in which they take their default value.

    Order. The order of the keys in the configuration file is not important; however, the file will be read from top to bottom.

        Duplicate Keys. For duplicate keys, the last key specified in the file will give the configuration value.

    Ignored Lines. Lines made up of entirely whitespace, including a newline, are ignored.

    Comments. The pound sign # will be used to comment everything from the pound sign to the newline character \n. Comments are ignored and not parsed as configuration keys.

        Location. A comment may be inline with a valid configuration key/value or on a line by itself.

    Excluded Configuration Keys. The keys f, i, and o will not be able to be specified in the file. If even one is, it must be considered a fatal error, just like any other key not in the table above.

    Whitespace. The key and value are separated by any amount of whitespace (tabs and/or spaces).

Example Configuration File

harts 2       # 2 harts
m     on      # RV32M on
a     off     # RV32A off
bp    32      # Branch predictor table has 32 slots
bpD   3       # Default prediction is "Strongly Taken"
tlb   32      # TLB has 32 slots
mmu   on      # Turn MMU on
mem   512K    # 524,288 bytes
hz    10M     # 10,000,000 Hz
c1    dm      # L1 cache is direct-mapped
cS1   4K      # L1 cache is 4KB
c2    sa,4    # L2 cache is set-associative with 2^4=16 ways
cS2   8K      # L2 cache is 8KB
c3    fa      # L3 cache is fully-associative
cS3   16K     # L3 cache is 16KB
cB1   4       # Block size of L1 = 2^4 = 16B
cB2   5       # Block size of L2 = 2^5 = 32B
cC    dir     # Directory cache coherency
#############################################################
## Anything after the pound sign # is ignored as a comment ##
#############################################################
# Blank lines and lines with only whitespace are ignored, too.



# The following line is commented and will not be parsed
#cB2 6
cC    snoop   # Duplicate key, but since this is lower, snoop is the value taken.

	Just like the command line arguments, these configuration keys can be specified in any order. If a key is specified more than once, then the last value in the file will be taken. Any invalid key or invalid value must give a fatal error.
Configuration Precedence

    Command line switch

    Configuration file

    Default value

	I recommend you: first, create a map, or other such data structure, and set each key to its default setting. Second, overwrite the map key values with the configuration file key values (if applicable). Third, overwrite the map key values with any command line switches.
Cache

    Cache Levels. Your machine must support up to level 3 cache.

    Per-HART Cache. Levels 1 and 2 will always be per-HART.

    Global Cache. Level 3 will always be shared for all HARTs.

    Coherency. Cache coherency can be specified by the cC key to use none, snoop, or dir for no coherency, snooping coherency, or directory coherency, respectively.

        Protocol. You will use the Modified, Exclusive, Shared, Invalid (MESI) protocol.

	Because L3 is shared across HARTs, main memory and it are your primary source of cross-thread contention. Guard it carefully; see Multithreading and Locking.
Branch Predictors

    Branch Target Buffer. If turned on, there will be a branch target buffer for every HART with the number of slots in each specified by the configuration -bp switch.

    HART Configuration. The configuration of the buffer will be the same for every HART.

    Table Specification. The branch target buffer will hold the memory address of the branch instruction itself and the 2-bit history of the branch.

    Default Prediction for Compulsory Misses. On a branch target buffer compulsory miss (i.e., the branch instruction has not been seen before), you will put the default branch prediction in the table.

SATP Register

    SATP when MMU is Disabled. The SATP register is a CSR that can be hardwired to 0 if the -mmu switch is set to off.

        SATP Hardwired to 0. In this configuration, SATP will always be 0 no matter what is written to it.

    Default SATP State. If the MMU enabled, either specifically or by default, then SATP will start as 0, but it can be turned on by software.

        SATP Modes. Recall MODE is bit index 31 which can be 0 (BARE mode) or 1 (SV32 mode).

Pipeline Stages

    Two-Phase Pipeline Clock. All five (5) pipeline stages will have two functions: (1) rising_edge and (2) falling_edge.

        Rising Edge Clock. On the rising edge of the global clock, the rising_edge function will be called to completion.

        Falling Edge Clock. Then, on the falling edge of the global clock, the falling_edge will be called to completion.

    Cycle Speed. The rising edge and falling edges will both be completed within the configured 1/Hz or the instruction speed, whichever is slower.

        Errors. Cycle speeds that are too fast will not cause errors slow instructions will run to completion regardless of the speed of Hz.

    Read on Rising Edge. Recall that the rising edge of the clock is where the source operands are loaded and most of the stage is completed.

    Write on Falling Edge. The falling edge is where the intermediate registers, which are the registers in between each pipeline stage, take their new values.

Two-Phase Clock and Intermediate Registers

Think of one clock tick as two ordered phases that every stage observes in lockstep:

    Rising edge (compute). Each stage reads the intermediate register on its input side (the value latched by the previous stage on the last falling edge) and computes its result into a private "next" buffer. Nothing that another stage can observe changes during this phase.

    Falling edge (latch). Each stage copies its "next" buffer into the intermediate register on its output side. This is the only phase in which the visible pipeline state advances.

    Double Buffering. A stable "current" latch that is read, plus a "next" buffer that is written is the single most important structural decision in the project.

    Mutual Exclusion. If every stage reads only "current" latches on the rising edge and writes only "next" buffers, then latches into "current" on the falling edge, no two stages ever touch the same live value at the same time, which is what makes the multithreaded design tractable.

        Example. See Multithreading and Locking.

Clocking on Register File

The integer register file follows the same two-phase clock as the intermediate pipeline registers.

    Decode on Rising Edge. The decode stage reads an integer register on the rising edge.

    Write on Falling Edge. The writeback stage writes an integer register on the falling edge.

    Mutual Exclusion. Because reads and writes are separated into different phases, decode and writeback within one HART never race on the register file.

    Hazards. The trade-off is that a producer’s result is not visible to a later dependent reader until the end of the producer’s writeback cycle, which is what creates data hazards.

        Example. See Pipeline Hazards.

Multithreading and Locking

Each of the five stages runs in its own thread, and you may have up to sixteen HARTs, so a naive design can easily deadlock or produce non-deterministic, and hence ungradeable, output.

Follow these guidelines:

    Synchronize the two phases with a barrier. Create a barrier that all stage threads (per HART) rendezvous on twice per clock: once at the end of the rising edge and once at the end of the falling edge. A barrier (C++ std::barrier, Java CyclicBarrier/Phaser, C# System.Threading.Barrier, Rust std::sync::Barrier) guarantees no thread starts the next phase until every thread has finished the current one.

        Determinism. Using barriers and locking turns the whole simulation into a deterministic, repeatable machine, which you want for both debugging and grading.

            Cycle Speed. This determinism is the reason that your cycle speed is the slower of 1/Hz or the host instruction itself.

    Prefer phase separation over fine-grained locks. If every shared latch is only read during the rising edge and only written (into a separate buffer) then swapped during the falling edge, the barrier alone provides all the mutual exclusion you need for per-HART pipeline state.

	Reach for locks only for state that is genuinely shared across HARTs.

    Lock the shared structures. The following are shared and must be protected:

        Shared L3 cache. Guard with a mutex. To reduce contention, consider one lock per set rather than one global cache lock.

        Main memory. Guard with a mutex or a reader/writer lock (many concurrent readers, exclusive writers).

        Coherency traffic. Snooping (MESI) requires a serialization point. Model the "bus" as a lock so that at most one coherence transaction is in flight at a time. A directory (dir) can use a per-line lock instead of a global bus lock.

        Standard I/O. putchar/getchar syscalls from different HARTs must not interleave a single character’s worth of I/O; guard STDOUT/STDIN with a lock.

    Always acquire locks in a fixed global order, The simplest deadlock-free rule for the cache hierarchy is to acquire outer to inner: L1 → L2 → L3 → RAM, and never the reverse. When locking by address (e.g., AMO or a cache set), acquire in ascending address/index order. Document your ordering in BUILD.md.

    Use RAII / scoped locks. Prefer std::lock_guard/std::scoped_lock (C++), synchronized/try-finally (Java), and lock (obj) { …​ } (C#) so a lock is released even on an early return or exception.

    Make AMO instructions truly atomic. An RV32A read-modify-write must appear indivisible to other HARTs. Implement it by holding the memory (or target cache-line) lock across the entire load-modify-store, or by backing the operation with a language atomic (std::atomic, java.util.concurrent.atomic, Interlocked, std::sync::atomic).

        Load-Reserved/Store-Conditional. For the LR and SC instructions, track the reservation set and invalidate it on any conflicting write.

    Do not busy-wait. Spinning on a flag wastes CPU and can starve other stage threads. Use the barrier and, where you must wait for a condition, a condition variable rather than a spin loop.

	A common bug is a stage thread that reads a latch another stage is currently writing. If you ever see this, it almost always means you wrote directly into a current latch during the rising edge instead of into a next buffer. Re-check the double-buffering discipline before adding locks.
Part II: Executable and Linkable Format (ELF)

    Submit File. Write your ELF loading code in its own source code file.

    ELF File Format. The executable and linkable format (ELF) is the executable format for Linux and many other UNIX flavors. You will be reading an ELF file and storing the component sections into memory before running it.

        32-bit ELF Files. The 32-bit ELF format is different from the 64-bit ELF format. This includes the size of the structures and the order of the fields in the structures.

    ELF Header. The first part of an ELF file is the ELF header, which for a 32-bit ELF file has the following format.

        Target Architecture. Your target architecture is 32-bit, little-endian, RISC-V, and all files must be executables. The 32-bit ELF header is exactly 52 bytes.

Table 3. ELF Header (EH)

Field
	

Offset
	

Size
	

Description

e_ident
	

0
	

4
	

[0] = 0x7f, [1] = 69, [2] = 76, [3] = 70 (spells \x7fELF).

e_bitsize
	

4
	

1
	

0 = none, 1 = 32-bit, 2 = 64-bit

e_endian
	

5
	

1
	

0 = none, 1 = little-endian, 2 = big-endian

e_filever
	

6
	

1
	

Ignore

e_osabi
	

7
	

1
	

Must be == 0.

e_abiver
	

8
	

1
	

Ignore

e_padding
	

9
	

7
	

Nothing, pads out e_type below to align by 16 bytes.

e_type
	

16
	

2
	

0 = none, 1 = relocatable, 2 = executable, 3 = shared object

e_machine
	

18
	

2
	

The machine target for this file. 243 = RISC-V

e_version
	

20
	

4
	

Must be == 1.

e_entry
	

24
	

4
	

The memory address of the starting instruction.

e_phoff
	

28
	

4
	

Program header offset from the top of the file.

e_shoff
	

32
	

4
	

Section header offset from the top of the file.

e_flags
	

36
	

4
	

Flags regarding the ELF file.

e_ehsize
	

40
	

2
	

The size of the ELF header in bytes.

e_phentsize
	

42
	

2
	

Program header entry size.

e_phnum
	

44
	

2
	

Number of program headers in the file.

e_shentsize
	

46
	

2
	

Section header entry size.

e_shnum
	

48
	

2
	

Number of section headers in the file.

e_shstrndx
	

50
	

2
	

The index of the string section of the section header.
	All multi-byte header fields are little-endian, matching your virtual machine and host.
Program Header

    ELF Sections. Most of the ELF file can be ignored since we are not using it to link or relocate objects within a file.

    Program Table. The only section we care about is the program table, which is located e_phoff bytes into the file from the beginning of the file.

        Program Header. When we get to e_phoff we will have a program header, which has the structure below.

        Multiple Headers. The program header is exactly 32 bytes, and there will be e_phnum number of program sections in the ELF file, and hence, e_phnum number of headers for each program section.

        Copying Sections. You need to copy all loadable sections (p_type == PT_LOAD (1)) into memory in the proper order.

            Finding Data in ELF File. The data in the file is located starting at p_offset to be copied into the memory starting at p_vaddr.

            Section Size. There are p_filesz number of bytes you need to copy from the file into memory.

            File Size vs. Memory Size. The p_memsz field tells you the number of bytes that section will occupy in memory whereas the p_filesz will be the number of bytes that need to be copied from the file into memory. For the most part, these two will be equivalent. However, if the p_memsz is greater than p_filesz, this tells you the segment is larger than what is coming from the file. The rest of the bytes (p_memsz - p_filesz) will be 0.

    Entry Point. When everything is copied, your machine will start executing instructions at the address given by e_entry.

Table 4. ELF Program Header (PH) Field 	Offset 	Size 	Description

p_type
	

0
	

4
	

Segment type

p_offset
	

4
	

4
	

The offset from the start of the file where the program data is located.

p_vaddr
	

8
	

4
	

The virtual address where this data will be in memory.

p_paddr
	

12
	

4
	

The physical address where this data will be in memory (typically ignored).

p_filesz
	

16
	

4
	

Size of the data in the file.

p_memsz
	

20
	

4
	

Size of the data in memory.

p_flags
	

24
	

4
	

Flags about the section, including read, write, and execute permissions.

p_align
	

28
	

4
	

The alignment of this section.
ELF Reading Sequence

    Error Checking. You first need to see if the ELF file is legitimate. You do not want to load an ELF file that is not for your specific machine.

        Check Sequence. This means you need to check:

            e_ident. it is actually an ELF file by verifying e_ident.

            e_type. check that the file is an executable by checking e_type.

            e_machine. check that the file targets RISC-V by checking e_machine.

            e_bitsize. check that the file is for a 32-bit architecture by checking e_bitsize.

    Program Table. After the ELF file is verified, you need to start loading it by seeking to the program table. The program table includes a header (PH), which you will need to read.

        p_type. check that p_type is PT_LOAD. Skip any segment that is not loadable.

        p_offset. seek in the ELF file to the byte offset given in p_offset.

        p_vaddr. copy p_filesz bytes from the file (starting at p_offset) into memory starting at address p_vaddr.

        Zero-fill. If p_memsz is greater than p_filesz, set the remaining p_memsz - p_filesz bytes in memory (immediately after the copied data) to 0. This is how the .bss segment is created.

    Entry Point. Finally, when all of that is copied, the entry point address (e_entry in the ELF header) needs to be set in the program counter register (read below).

	Copy exactly p_filesz bytes from the file, never p_memsz. Copying p_memsz bytes reads past the segment’s on-disk data and corrupts memory. The extra p_memsz - p_filesz bytes come from zeroing, not from the file.
Testing

    Flat Binary Test File. I recommend testing your ELF loader by storing the memory back into a binary file. Then, check the difference between the memory dump and the flat binary.

    View ELF Utility. I wrote a view ELF utility that gives you information about the ELF file.

    Dumping ELF Memory. If you give this utility two arguments, the second is a memory dump of the 1 MiB machine memory with the ELF loaded into it. Since the machine doesn’t actually run, the rest of the memory is 0.

View ELF Example

~> /home/smarz1/courses/cosc530/isaproject/tests/viewelf stdio.elf
Skipping non-loadable section #0
Loadable section #1. file offset = 0x1000, vaddr = 0x0000, filesz = 13796, memsz = 13796
Loadable section #2. file offset = 0x4708, vaddr = 0x3708, filesz = 02628, memsz = 02628
Loadable section #3. file offset = 0x4600, vaddr = 0x3600, filesz = 00262, memsz = 00262
Skipping non-loadable section #4
Program counter should be set to 0x000024f0.

Dump ELF Example

~> /home/smarz1/courses/cosc530/isaproject/tests/viewelf stdio.elf memdump.bin
Skipping non-loadable section #0
Loadable section #1. file offset = 0x1000, vaddr = 0x0000, filesz = 13796, memsz = 13796
Loadable section #2. file offset = 0x4708, vaddr = 0x3708, filesz = 02628, memsz = 02628
Loadable section #3. file offset = 0x4600, vaddr = 0x3600, filesz = 00262, memsz = 00262
Skipping non-loadable section #4
Program counter should be set to 0x000024f0.
Wrote 1048576 bytes to 'memdump.bin'.
~> hexdump -C memdump.bin | less
00000000  13 01 01 fa 23 2e 11 04  23 2c 81 04 13 04 01 06  |....#...#,......|
00000010  23 26 04 fe 93 07 10 00  a3 05 f4 fe ef 00 00 20  |#&............. |
00000020  ef 00 80 22 93 07 05 00  23 05 f4 fe 83 47 a4 fe  |..."....#....G..|
00000030  13 07 f0 0f 63 82 e7 08  13 07 f0 0f 63 46 f7 08  |....c.......cF..|
00000040  13 07 d0 00 63 8e e7 00  13 07 d0 00 63 4e f7 06  |....c.......cN..|
00000050  13 07 80 00 63 86 e7 04  13 07 a0 00 63 96 e7 06  |....c.......c...|
00000060  83 27 c4 fe 93 87 07 ff  b3 87 87 00 23 8c 07 fa  |.'..........#...|
00000070  93 07 84 fa 13 85 07 00  ef 00 c0 0b 93 07 05 00  |................|
 ** SNIP **

Part III: Fetching

    Submit File. Write your fetching code in its own source code file.

    Instruction Size. All instructions in the RV32IMA instruction set are 32 bits (4 bytes), and for this project, the bytes will be in little endian.

        Fetch Sequence. You will need to read four bytes starting at the program counter, which is initially set to e_entry from the ELF header.

        Instruction Counter CSR. You will need to increase the instruction counter register for the HART by one (1).

    Two-Phase Pipeline Stage. Your instruction fetch reads the PC and instruction on a rising-edge. It then writes the 32-bit instruction to its intermediate register, which is the input to the decode stage.

    Virtual Memory. You must use your memory seam to find the instruction since it may be in virtual memory, and hence, your MMU must translate it.

        Page Fault. If the fetch cycle faults, it will park the HART. The HART may be restarted by software by using the start_hart system call.

            Cause. You must keep track of what caused the HART to park. This status can be read by the software through the hart_status system call.

    Instruction Structure. Use the instruction structure given below.

    Incremental Use of Fields. All fields will be used after all five stages are implemented. You will continually use more and more fields, but for the fetching portion, you will only use the inst field.

    Branch Prediction. Your fetcher will have a 2-bit branch prediction table.

        Format. The branch prediction table will store the branch instruction’s PC address.

        2-bit. The branch prediction table will also store the 2-bit branch as not taken (0) or taken (1) as a shift register.

            Grading. You MUST implement this as a shift register. It must not be a list of if or switch statements.

        Default. If the branch’s address is not found in the branch predictor table, the prediction defaults to the value of the default branch prediction switch (0 = strongly not taken by default).

Table 5. Instruction Structure Field 	Size 	Description

pc
	

4
	

The memory address of the four-byte instruction.

inst
	

4
	

The four-byte instruction.

left
	

4
	

The left operand input to the ALU.

right
	

4
	

The right operand input to the ALU.

result
	

4
	

The output of the ALU.

disp/strval
	

4
	

The displacement for BRANCH/JUMP instructions or the value to store for STORE instructions.

rd
	

1
	

The destination register index (0 - 31)

memop
	

1
	

0 = No mem op, 0b0XX = Load mem op, 0b1XX = Store mem op

aluop
	

1
	

see ALU Operations below
	XX will be 01 for byte, 10 for halfword, and 11 for word.
	This per-instruction structure is your intermediate (pipeline) register. Keep two copies per boundary to mark the "current" one a stage reads and the "next" one it writes as described in Multithreading and Locking. When you must inject a bubble (see Pipeline Hazards), the approach is a NOP: ADDI x0, x0, 0 (0x00000013) to ensure there are zero side effects.
Part IV: Decoding

    Submit File. Write your decoding code in its own source code file.

    Decoding. Decoding an instruction needs to start by what type of instruction it is.

    Register File. The register file is used twice.

        Decode Stage. The decode stage (this stage) reads from the register file on a rising edge.

        Writeback Stage. The writeback stage also uses the register file, but to avoid race conditions, it only writes on a falling edge.

    Instruction Types. There are six types you will need to decode: register (R), immediate (I), store (S), branch (B), upper (U), and jump (J). Each is exactly 32 bits, but each has a different meaning for those bits.

        Operation Code (opcode). All have a 7-bit opcode from 6:0. Each opcode will decode to a specific type, and no opcode decodes to more than one type.

    Illegal Instructions. Instructions that your machine does not support must trigger an illegal instruction. This will park the HART, but the HART may be restarted through a system call.

        Tracking Illegal Instructions. Your HART will report it parked due to an illegal instruction via the hart_status system call, so it’s important you keep track of the state of the HART based on how it got parked.

    Instruction Type Fields. The field settings of each type is in the instruction types table below.

Table 6. RISC-V Instruction Types

31
	

27
	

26
	

25
	

24
	

20
	

19
	

15
	

14
	

12
	

11
	

7
	

6
	

0
	

funct7
	

rs2
	

rs1
	

funct3
	

rd
	

opcode
	

R-type

imm[11:0]
	

rs1
	

funct3
	

rd
	

opcode
	

I-type

imm[11:5]
	

rs2
	

rs1
	

funct3
	

imm[4:0]
	

opcode
	

S-type

imm[12|10:5]
	

rs2
	

rs1
	

funct3
	

imm[4:1|11]
	

opcode
	

B-type

imm[31:12]
	

rd
	

opcode
	

U-type

imm[20|10:1|11|19:12]
	

rd
	

opcode
	

J-type
Opcode

    Opcode Usage. The opcode tells us the type of instruction, but also the category that instruction belongs to.

        Opcode Category. The opcode mapping table below shows the general category each opcode resolves into.

    Row/Column. The columns are the three bits encoded in the instruction [4:2], and the rows are the two bits ahead of the instruction at bits [6:5].

        32-bit Encoding. All 32-bit instructions have bits 11 in bit positions [1:0].

    Instruction Type Support. Your machine will need to support the following instruction categories:

        LOAD (00_000; I type)

        STORE (01_000; S type)

        BRANCH (11_000; B type)

        JALR (11_001; I type)

        JAL (11_011; J type)

        OP-IMM (00_100; I type)

        OP (01_100; R type)

        SYSTEM (11_100; I type)

        AUIPC (00_101; U type)

        LUI (01_101; U type)

        AMO (01_011; see https://web.eecs.utk.edu/~smarz1/docs/riscv-spec.html#ext:a)

Table 7. RISC-V base opcode map, inst[1:0]=11

inst[4:2]
	

000
	

001
	

010
	

011
	

100
	

101
	

110
	

111 (>32b)

inst[6:5]

00
	

LOAD
	

LOAD-FP
	

custom-0
	

MISC-MEM
	

OP-IMM
	

AUIPC
	

OP-IMM-32
	

48b

01
	

STORE
	

STORE-FP
	

custom-1
	

AMO
	

OP
	

LUI
	

OP-32
	

64b

10
	

MADD
	

MSUB
	

NMSUB
	

NMADD
	

OP-FP
	

OP-V
	

custom-2/rv128
	

48b

11
	

BRANCH
	

JALR
	

reserved
	

JAL
	

SYSTEM
	

reserved
	

custom-3/rv128
	

≥80b
Supported Instructions

    Instructions. The instructions your machine must support are in the RISC-V unprivileged manual chapter 2.

        Instruction Explanations. Detailed explanations on what these instructions do are in the RISC-V unprivileged manual chapter 2.

    Shift Amount Field. The shamt field for SLLI/SRLI/SRAI is the "shift amount", which is five bits since five bits support a shift range of 0 to 31.

    Extended Opcodes. Opcode 1110011 is used for multiple instructions, so ensure that for ECALL, all of the other fields are as presented above before assuming it’s an ECALL instruction.

ALU Operations

    ALU Operation Table. The arithmetic and logic unit (ALU) will perform the operations listed below.

        Restriion. Do not add any other operations to the ALU.

enum AluOp {
    Add,         // Signed addition
    Sub,         // Signed subtraction (or comparison for BRANCH)
    Mul,         // Signed multiplication
    Div,         // Signed division
    DivU,        // Unsigned division
    Rem,         // Signed remainder
    RemU,        // Unsigned remainder (modulo)
    LeftShift,   // Logical left shift
    RightShiftA, // Arithmetic right shift
    RightShiftL, // Logical right shift
    Or,          // Bitwise inclusive OR
    Xor,         // Bitwise exclusive OR
    And,         // Bitwise AND
};

Decoding Operands

    Decode Stage. The decode stage needs to load both operands.

        R-Type. For R-type instructions, both operands come from the register file.

        I-Type. For I-type instructions, the left operand comes from the register file, and the right operand comes from the 12-bit immediate encoded in the instruction, sign extended to 32 bits.

        U-Type. There are two U-type instructions, LUI and AUIPC.

            LUI. The LUI instruction adds the upper immediate to the value 0 for the ALU operation.

            AUIPC. The AUIPC instruction adds the upper immediate to the program counter (memory address) of the AUIPC instruction itself.

        S-Type. The S-type instruction needs to use left/right as inputs to the ALU to calculate the memory address, which is comprised of the register value plus the offset (sign extended to 32 bits). The value of that needs to be stored comes from the register file, but it is stored in the strval field in the structure.

            Register Meaning. The stored value is in rs2, and the base memory address is in rs1.

        B-Type. The B-type instruction is kind of like the set-on-less-than set of instructions, except that the result determines what is added to the program counter in the writeback stage.

        J-Type. The J-type instruction is an unconditional addition to the program counter, which is the sign-extended 21-bit immediate (sign extended to 32 bits) added to the current program counter. The ALU will not perform any actions.

            Jump and Link to Register (JALR). JALR (jump-and-link-to-register) is an I-type, not a J-type instruction.

    Relative PC. All B-type and J-type instructions are PC-relative. This means that the immediate is directly added to the program counter of the branch or JAL instruction.

    Sign Extension. By default, all immediates encoded in instructions are sign-extended. The sign bit for ALL instructions is located at bit index 31, which is the most significant bit of the 32-bit instruction.

Decoding ALU Operation

    ALU Operations. Each instruction type generates the ALU operation differently.

        R-Type. For R-type instructions, the ALU operation is determined by the opcode and funct3.

            Same funct3. For a handful of instructions, the opcode and funct3 are the same, so the funct7 determines the operation.

        I-Type. For I-type instructions, the ALU operation is determined by the opcode and funct3.

            Note. There is no funct7 for I-type instructions.

Part V: Executing

    Submit File. Write your executing code in its own source code file.

    Execute Stage. The execution stage is the ALU stage.

        Input. Your ALU will take the aluop field and perform that operation.

        Result. The result will be stored in result.

    Branch Prediction. The execute stage is where you can verify your branch predictor. See Control Hazards (branches and jumps) below.

    Load and Store. For the LOAD and STORE instructions, the ALU will calculate the memory address plus offset. This will be done via the aluop ADD. The ALU does not look at the instruction.

    Operand Forwarding. The execute stage is where operand forwarding resolves.

        Identifying RAW Hazard. Immediately before running the ALU, check whether a more recent (not-yet-written-back) instruction produces one of this instruction’s source registers.

        Resolving RAW Hazard. If you detect the situation above, sutitute that forwarded value for the stale value read from the register file. See Pipeline Hazards.

    Status Flags. The ALU will also produce four status flags: NZCV for negative, zero, carry, and overflow, respectively.

	Comparisons for the set-on-less-than or branch instructions are done by taking the difference of the two operands and inspecting the result.
Computing the NZCV Flags

The cleanest way to produce all four flags is to route every additive operation through one wide (at least 33-bit) unsigned addition and read the flags off that single result. Treat subtraction as an add of the two’s complement: a - b = a + (~b) + 1. Because BRANCH and the set-on-less-than instructions all use the Sub op, this one code path answers every comparison.

Let a and b be the 32-bit operands, and compute the sum in a wider unsigned accumulator so the 33rd bit survives:

    ADD: wide = (uint64)a + (uint64)b

    SUB: wide = (uint64)a + (uint64)(~b) + 1 (equivalently (uint64)a + (uint64)(uint32)(-b))

Let r = (uin2)wide be the 32-bit result. Then:
Flag 	How to compute

N
	

Sign bit of the result: (r >> 31) & 1.

Z
	

Result is zero: r == 0.

C
	

Carry/borrow out of bit 31: (wide >> 32) & 1. For Sub, a carry-out of 1 means no borrow, i.e., a >= b when both are treated as unsigned.

V
	

Signed overflow. For Add: ((~(a ^ b) & (a ^ r)) >> 31) & 1. For Sub: (((a ^ b) & (a ^ r)) >> 31) & 1.

Once the Sub op has set NZCV, every branch and set-less-than is just a combination of flags. No second comparison is needed:
Instruction 	Condition 	Meaning

BEQ
	

Z == 1
	

a == b

BNE
	

Z == 0
	

a != b

BLT / SLT
	

N != V
	

a < b (signed)

BGE
	

N == V
	

a >= b (signed)

BLTU / SLTU
	

C == 0
	

a < b (unsigned, i.e., a borrow occurred)

BGEU
	

C == 1
	

a >= b (unsigned, no borrow)

For SLT/SLTU, the ALU result is just the condition bit placed in bit 0 (result = (N != V) ? 1 : 0 and result = (C == 0) ? 1 : 0, respectively).
	Pin down your carry convention and never reverse it. This document defines C from subtraction so that C == 1 means "no borrow" (a >= b unsigned). If you instead treat C as the raw borrow bit, every unsigned branch (BLTU/BGEU) and SLTU silently inverts, which is a miserable bug to find late in the semester. Compute C one way, write a unit test for BLTU/BGEU at the 0xFFFFFFFF boundary, and leave it alone



Part VI: Memory

    Submit File. Write your memory code in its own source code file.

    Load and Store. The memory stage is only used for AMO, LOAD, and STORE instructions.

        AMO. Atomic memory operations read-modify-write memory where only the write is visible to other HARTS. In other words, the memory operations cannot be interrupted.

        Store. The STORE instructions will use the strval value to store to the memory address calculated by the ALU and stored into result.

        Load. The LOAD instruction will take the result, load the value from memory, and store the value from memory into result.

            Sign Extension (signed). The lb and lh instructions will sign-extend to fill the 32 bits.

            Zero Extension (unsigned). The lbu and lhu instructions will zero-extend to fill 32 bits.

    LOAD Result Overwrite. Overwrite the result field with the output of the memory stage if memop is LOAD. The actual write to the destination register will be performed in the writeback stage.

    Memory Seam. Just like the fetch stage, you must use your memory seam to AMO/LOAD/STORE the value since the address might be a virtual memory address needing translation.

    Page Faults. Page faults cannot be resolved by your virtual machine since there is no operating system on top of it. If an AMO/STORE or LOAD faults, park the HART.

        Restarts. The faulting HART can be restarted by using the start_hart system call.

        Status. The page fault can be read by the software through the hart_status system call, so it’s important to track what caused your HART to park.

	The memory stage is the main source of structural stalls. On a cache miss the stage must wait while the line is fetched from a lower level (or main memory), and it must contend for the shared L3/memory locks. When memory cannot complete in one tick, stall the pipeline behind it rather than advancing with stale data. See Pipeline Hazards.

Part VII: Writeback

    Submit File. Write your writeback code in its own source code file.

    Writeback Stage. The writeback stage writes the result into the rd (register destination) in the register file.

        Zero Register (x0). The zero register, x0, discards writes and always reads as 0.

            No RD. Instructions that do not have a destination register, such as a B-type or S-type, then rd will be set to 0, so the writeback stage WILL ALWAYS WRITE, but since rd=0 is hardwired to 0, it has the same effect as discarding the write.

    System Instructions. For the ECALL instruction, the writeback stage will execute the system call. This allows the system call to perform its action on the rising edge and write its result, if there is one, to the destination register.

        System Call Interface. You will need to support a system call interface.

            ABI. The system call number will be placed in the a7 register (x17). Then, the arguments to the system call will go into a0 through a6 (x10 through x16).

        System Calls. The system call table below contains the system calls your machine must support.

Table 8. System Calls Call 	a7 	Description

Virtual Machine Calls 0x0X

exit
	

0x00 (0)
	

Exits the virtual machine. The parameter a0 will be the exit code. Your virtual machine will also exit with this code, such that the host operating system can read it.

IO Calls (0x1X)

putchar
	

0x10 (16)
	

Puts the character in the lower 8 bits of a0 to standard output (or to the output file if -o was given).

getchar
	

0x11 (17)
	

Reads the next character from standard input and places the character into a0. If there is no character, this will return -1. This system call does NOT block.

HART Management (0x2X)

start_hart
	

0x20 (32)
	

Starts a given HART, sets the given SATP register, and jumps to the given PC. If HART is already started, this does nothing. The HART ID to start is in a0, the value to set the SATP register is in a1, the memory address to jump the HART to is in a2, and an "opaque" value is stored into a3. This register will just be passed to the waking HART as it was found. This is typically used to store data on what a HART should do once it wakes. Returns 0 (false) if the HART ID is invalid or 1 (true) if the HART starts.

stop_hart
	

0x21 (33)
	

Stops the HART that calls this system call. There are no parameters for this system call. If ALL HARTs are stopped, your virtual machine will terminate as if exit was called.

hart_status
	

0x22 (34)
	

Gets the status of the given HART. The request HART id will be in the a0 register. See HART Status System Call for what this call returns.

Custom Calls (0x1XXX)

    Return Register. The requested value will be in the a0 register after the system call executes.

    Invalid System Call Number. Any invalid system call number will return 0xdeadbeef in a0.

        Custom System Calls. You may use any system call number between [0x1000..0x1FFF] for your own purposes. We will never test with system call numbers in this range.

	Because syscalls run in writeback and multiple HARTs can reach writeback in the same tick, putchar/getchar must serialize on the shared I/O lock so characters from different HARTs do not interleave mid-write. exit must signal all stage threads to drain and stop cleanly. Do not leave threads blocked on the barrier!
Multi-HART Bootstrapping

    HART Race. Your machine has -harts hardware threads, and ALL HART’s will be set to e_entry which begins the "HART race".

        Software Parking. It is up to the software to control the HARTS. Typically, the software will read the mhartid and park all non-0 HARTs by having each call stop_hart.

    HART Numbers. The HART ID number will start with 0 and go to num_harts - 1.

    One Address Space. There is a single memory image. A started HART executes the same program already in memory; it simply begins fetching at the entry PC it is given (typically a function the program wants to run on another core).

Dormant HART State

    Dormant Threading. A dormant HART does not stop the host thread. Its pipeline stage threads stay alive and continue to meet the barrier. Therefore, the barrier’s counter does not change based on a HART’s state (see Multithreading and Locking).

        Pipeline Bubbles. A dormant HART produces NOPs and freezes the program counter (aka a pipeline bubble).

    Cache MESI Protocol. A dormant HART’s caches will sit in an all-Invalid state; therefore, no special action is needed at wake time.

        Waking. When start_hart releases a HART, and it touches a cache line that another HART holds in Modified, your normal MESI transitions handle it.

Table 9. Dormant HARTs Aspect 	Dormant HART behavior

Stage threads
	

Alive; hit the barrier twice per tick so the party count stays constant.

Fetch
	

Does not read memory; injects a bubble every tick.

Program counter
	

Frozen (no advance).

Register file/CSRs
	

Initialized and stable; mhartid already reads its own id.

L1/L2 caches
	

Valid but empty (all lines Invalid) so the HART is a legal MESI participant the moment it starts.

Coherency
	

Generates no bus traffic while dormant.
HART Start/Stop System Calls

The HART management system calls include starting and stopping (parking) HARTS. Like all syscalls, they execute in the writeback stage.

    ABI. start_hart passes the target id in a0 (x10), the SATP value in a1 (x11), the entry PC in a2 (x12), and one argument in a3 (x13).

        Initializing Registers. Your machine will set the program counter and SATP and a3 register of the requested HART in a0.

    Phase Alignment. start_hart runs in in the calling HART’s writeback on a rising edge, but it writes to another HART’s PC and registers. To avoid a race with that HART’s decode stage, apply the target’s started state on the falling edge (same latch discipline as everything else). Then, the target HART begins fetching on the next rising edge.

    Virtual Address in PC. Since the SATP register is set before the fetch, the fetch may be a virtual memory address. However, if the caller sets SATP.MODE=0 in a1, then the fetch will be a physical memory address.

    Restart. A HART that was stopped may be started again. The stop_hart system call returns a HART to the dormant state only and does not destroy it.

HART Status System Call
Table 10. hart_status Return Values Returns 	Description

-1
	

The HART doesn’t exist.

0
	

The HART is running.

1
	

The HART is parked due to a stop_hart system call.

2
	

The HART is parked due to an AMO/STORE page fault.

3
	

The HART is parked due to a LOAD page fault.

4
	

The HART is parked due to a FETCH page fault.

5
	

The HART is parked due to an illegal instruction.

6
	

The HART is parked due to an access fault.
Edge Cases

    Handling Edge Cases. Handle each of the edge cases below explicitly.

Table 11. HART Management Edge Cases Case 	Required behavior

start_hart on an already-running HART
	

Error; ignore the request.

start_hart with id >= num_harts
	

Error (illegal HART id).

start_hart with id < 0
	

Error (illegal HART id).`

start_hart on a previously stopped HART
	

Allowed; the HART restarts at the new passed PC.

stop_hart on the caller itself
	

Allowed; the HART re-parks at the end of the current instruction.
Termination

    Termination Criteria. Your virtual machine terminates (exits) when either:

        Any HART executes the exit syscall (this terminates the whole machine), or

        Every HART is dormant/stopped at once (nothing left to run).

    No Running HARTs. If stop_hart brings the running-HART count to zero, trigger the same clean drain-and-shutdown path as exit.

        Cleanup. Signal all stage threads to release the barrier and stop.

        Deadlock. Never leave a thread blocked on the barrier.

Determinism

    Racing WB Stage. When multiple HARTs reach writeback in the same tick, their side effects (e.g., putchar/getchar/start_hart/stop_hart) must be serialized in a fixed order for reproducible grading output.

        HART Synchronization Order. Service HART side effects in ascending HART id order within a tick, and serialize I/O on the shared I/O lock described in Multithreading and Locking.



Pipeline Hazards: Stalling and Forwarding

Once you overlap five instructions all together, a later instruction may need a value that an earlier, still-in-flight instruction has not yet produced. These are pipeline hazards, and you must handle them to get correct results. There are three kinds.
Data Hazards

Recall the two-phase clock: decode reads the register file on the rising edge, and writeback writes it on the falling edge. That means a producer’s value is not visible in the register file until the end of its writeback cycle. Consider three dependent instructions:

        c1   c2   c3   c4   c5   c6
 I1 :   F    D    E    M    W
 I2 :        F    D    E    M    W
 I3 :             F    D    E    M    W

If I1 writes x5 and I2/I3 read x5, then I1 writes x5 on the falling edge of c5. But I2 reads the register file in decode on the rising edge of c3, and I3 on the rising edge of c4 (both before c5). Even an instruction decoding in c5 reads on the rising edge, before I1 writes on the falling edge. So the three instructions following a producer will read stale register values unless you do something about it. You have two tools: stalling and forwarding.
Stalling (always correct, slower)

Detect the hazard in decode: if either source register (rs1/rs2) of the instruction in decode matches the rd of any instruction currently in execute, memory, or writeback, and that rd != 0, the instruction actually writes a register, and the operand cannot use Forwarding (fast path), then stall:

    Freeze the program counter and the fetch/decode latch so fetch and decode present the same instructions next tick.

    Inject a bubble (NOP) into the decode/execute latch.

Hold the stall until the producing instruction has written back and the value is readable. This is simple to reason about and a good first implementation to validate correctness before adding forwarding.
Forwarding (fast path)

Add forwarding paths from the two most recent pipeline latches back into the execute stage’s ALU inputs:

    From the execute/memory latch (the ALU result of the instruction one step ahead).

    From the memory/writeback latch (the result of the instruction two steps ahead).

Just before the ALU runs, for each source operand:

    If the execute/memory instruction has rd == rs, and rd != 0 and it writes a register, use its result.

    Else if the memory/writeback instruction has rd == rs, use its result.

    Else use the value read from the register file.

The nearer source (execute/memory) has priority because it is the most recent producer.
	Forwarding reads other stages' latches, so it must read the stable "current" latches during the rising edge. You never read a "next" buffer another stage is writing. With the two-phase barrier this is automatic. All "current" latches are frozen during the rising edge.
The Load-Use Hazard

A LOAD does not have its value until after the memory stage. If the very next instruction needs that loaded value, forwarding cannot deliver it in time, and the data simply does not exist yet when the consumer reaches execute. You must stall exactly one cycle, then forward from the memory/writeback latch.

You can detect it in decode. The instruction in execute is a LOAD (memop is a load) and its rd matches the rs1 or rs2 of the instruction in decode. When detected, insert one bubble and freeze fetch/decode for one tick.
Control Hazards (branches and jumps)

Branch taken/not taken is resolved in the EX stage. So, for a branch/jump:

    Compute taken/not-taken. from the NZCV flags (branch) or force taken (JAL/JALR).

    Compute the actual target.

    Compare taken and target. against what the predictor guessed in fetch.

        If they differ, you have a misprediction. Then do:

            Squash the instructions currently in IF and ID (turn them into bubbles).

            Redirect the PC (fetch) to the correct target next cycle.

            Update the branch predictor / BTB with the real outcome.

        If they match then speculation was correct, do nothing.

Structural Hazards

Two instructions may need the same resource in the same tick, which is most commonly the shared L3 cache or main memory, or a cache miss that cannot complete in one tick. Handle these by stalling the requesting HART’s pipeline (freeze the front end and bubble the affected latch) until the resource is available, using the locks described in Multithreading and Locking. Do not advance a stage with data it has not actually received.
Implementing Bubbles and Stalls

    Bubble. There is no real NOP instruction, but instead, RISC-V chooses an instruction without side-effects, such as ADDI x0, x0, 0 = 0x00000013. It has rd = 0, memop = 0, and produces no register, memory, or PC side effects.

    Stall / freeze. Do not advance the PC, do not overwrite the frozen stage’s input latch so it presents the same instruction next tick, and load the downstream latch with a bubble so the rest of the pipeline keeps draining.

	Data and control hazards are per-HART concerns. Each HART has its own pipeline, register file, and predictor, so one HART’s hazards never involve another HART’s registers. Cross-HART correctness is instead a memory-ordering concern, handled by the cache-coherency protocol and by making AMO instructions atomic (see Multithreading and Locking). 

Recommendations

This is a semester-long project, and the parts are not independent. Decisions you make in the first two weeks (how the pipeline talks to memory, what a pipeline register looks like, how the clock drives the threads) determine whether the parts work together cleanly or force a rewrite.

My recommendations below are some good ways to design your project so that an early wrong turn does not cost you the entire semester.
Design the Hard-to-Change Things First

A handful of interfaces are touched by every later part. Get the API correct before you write the behavior behind them; you can refine the implementation later, but changing the interface ripples through everything.
Interface 	Why it must be stable from day one

Memory access (read(addr,size) / write(addr,size,val))
	

Fetch, load, and store all call it. Cache, the TLB, and the MMU eventually live behind this call. If stages poke a raw byte array directly, you will have to rewrite every stage when caching and translation arrive. See The Memory Seam.

Register file (read(idx) / write(idx,val))
	

Decode reads it, writeback writes it, forwarding inspects around it. Bake in the x0-is-always-zero rule and the read-on-rising / write-on-falling timing here, once.

Sign extension (sext(value, sign_bit))
	

Used by nearly every immediate in decode. Write the branchless version once and never think about it again.

Pipeline register (the instruction structure)
	

This struct is the only thing passed between stages. Every field you will ever need should have a home in it now, even if unused until a later part. Double-buffer it (current/next) from the start.

The clock / barrier
	

The two-phase, barrier-synchronized clock is the skeleton every stage hangs on. Build it and prove it deterministic before adding stages.

If you ever find yourself going around one of your interfaces (e.g., a stage that indexes the raw memory array, code that special-cases x0 in three different files, an immediate that relies on the host’s int width) treat it as a warning sign that your interface design was wrong. Fix the interface rather than adding more and more special cases.
The Memory Seam

The single most valuable structural idea in this project is to make all memory traffic go through one narrow interface, then layer the subsystems behind that interface:

stage   ↦  MMU (translate)   ↦  cache hierarchy (L1 → L2 → L3)   ↦  physical RAM

    Build the layers bottom-up: raw RAM first, then drop the cache in front of it, then address translation in front of that. Each layer honors the same read/write contract, so adding one never changes a caller.

    Recall that loads, stores, AND instruction fetches may all use cache.

    Your configuration switches are designed to let you disable upper layers for debugging: -cL 0 bypasses the cache, -mmu off forces BARE mode, -tlb 0 disables the TLB. Keep those bypass paths working the whole semester. A correctness bug is far easier to localize when you can turn caching and translation off and confirm the pipeline still produces the right answer.

The Weakest Link: Memory Speed

Return a latency as a cycle count as well as data from the memory interface. The pipeline can use that number to decide how many cycles to stall (see Pipeline Hazards). Building this early means the cache and memory can run slower later without any change to how stages stall.
Correctness Before Microarchitecture

Everything the cache, branch predictor, TLB, and MMU add is timing and statistics, never a change to what the program computes. Use that fact. Reach a functionally correct machine first, then layer performance features on top of a design you can already trust.

A milestone order that keeps you out of trouble:

    Functional core (golden reference). A single-instruction-at-a-time loop: fetch, decode, execute, memory, writeback, no overlap, no threads. Run the provided ELF test programs and get correct output from the syscalls. This slow interpreter becomes your golden reference; every later, fancier version must produce identical architectural results.

    Overlap into five threaded stages driven by the two-phase barrier clock, but assume no hazards yet (test with independent instructions).

    Hazards: add stalling first (always correct), then forwarding, then the load-use stall, then branch resolution and squashing.

    Branch prediction: add the 2-bit shift-register predictor and verify it only changes speed, not results, versus the golden reference.

    Memory system: add the cache hierarchy, then coherency, then the TLB and MMU, one layer at a time behind the memory seam.

    Multicore: bring up multiple HARTs last, once one HART is rock-solid.

Adding Features

After each part, diff your output against the golden reference from step 1. If the architectural result ever changes when you add a feature, you have a bug in that feature, not in the program. This one habit will save you more debugging time than anything else in the course.
Suggested Build Order

The parts of this document are written to be implemented roughly in order, but a few foundational pieces from later sections are worth pulling forward.
Step 	Build 	Covered

1
	

Config parsing (switches + file + precedence), memory allocation, register file, sign-extend
	

Part I

2
	

The two-phase barrier clock and the double-buffered pipeline register
	

Part I (Multithreading and Locking)

3
	

ELF loader, verified against viewelf memory dumps
	

Part II

4
	

Fetch (single stage) feeding the golden-reference loop
	

Part III

5
	

Decode: instruction types, operands, ALU-op selection
	

Part IV

6
	

Execute: the ALU and NZCV flags
	

Part V (ALU Operations)

7
	

Memory and writeback, including syscalls; full functional core complete
	

Parts VI, VII

8
	

Overlap the five stages; add hazards, then branch prediction
	

Pipeline Hazards

9
	

Cache hierarchy, coherency, TLB/MMU behind the memory seam; then multiple HARTs
	

Part I (Cache, SATP)
Testing and Hygiene

    Version control. Commit at every milestone and tag the working golden reference. When a later change breaks something, you can diff against a known-good state.

    Golden-diff harness. Keep a script that runs every test ELF and compares output to expected. Run it after every change; a feature that alters architectural output has a bug.

    Determinism is a feature. The barrier makes runs repeatable. If output changes between identical runs, you have a race, which is almost always a stage reading a "next" buffer or touching shared state without the right lock. Fix the race; do not paper over it.

    One concern per file. Each part is submitted as its own file, so keep clean seams between them from the beginning rather than untangling a monolith at submission time.

Wrong Turns to Avoid

These shortcuts feel fine early and quietly cripple you later:

    Poking raw memory from a stage. Bypasses the seam between the pipeline stages and where the cache/TLB/MMU must live. Always go through the memory interface.

    Hardcoding a single HART. Baking "HART 0" assumptions into the register file, predictor, or L1/L2 makes the multicore step a rewrite. Parameterize by HART id from the start.

    Skipping the double-buffered latch. Writing results directly into "current" latches works for a single instruction and then races the moment you go multithreaded.

    Forwarding before stalling. Get the always-correct stall working first; add forwarding as an optimization you can validate against it.

    Host-sized arithmetic for immediates and flags. Relying on the host’s int width for sign extension or the carry flag produces platform-dependent bugs. Do width-explicit math (see ALU Operations for the NZCV computation).