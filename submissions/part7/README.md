# README.7.md

## File locations
In this document, /project means the directory that holds main.cpp and the makefile.

| File                       | Location                                      |
| -------------------------- | --------------------------------------------- |
| main.cpp                   | /project/main.cpp                             |
| writeback.hpp / .cpp       | /project/writeback/                           |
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

## Changes to earlier parts
- **registers/registers.hpp** has one new ParkReason value, Stopped (line 48). It is the reason a HART is parked by stop_hart, and hart_status reports it as 1. It was added at the end so every older value keeps its number.
- **fetch/fetch.hpp and fetch.cpp**: falling_edge() has a fourth input, serializing (default false, so every older caller is unchanged). When it is true and redirectThisCycle is true, fetch drops the instruction it just fetched, sets the PC to the given address and publishes a bubble, without counting that fetch toward instret and without un-parking an instruction-fetch fault (fetch.cpp:132-143). The driver uses it to keep younger instructions out of the pipeline behind an ECALL or a CSR instruction (see Notes).
- **main.cpp** was replaced. The Part I to VI demos are gone, and main.cpp now only loads the ELF and runs the machine. It prints nothing to stdout except the program's own putchar output. Errors go to stderr. The old demo is not part of the submission.
- **makefile** now includes the writeback stage and a O2 flag.
- The ELF loader, configuration, branch predictor, decode, execute, memory stage, caches and MMU files are unchanged.

## Requirements
- g++ with C++23 support
- Linux since getchar uses the POSIX calls poll() and read()

## Build
From the project root (the directory that holds main.cpp and the makefile):

    make

Or compile manually with:

    g++ -std=c++23 -Wall -Wextra main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp elf/elf_loader.cpp fetch/fetch.cpp branchpredictor/branchpredictor.cpp decode/decode.cpp execute/execute.cpp memstage/memstage.cpp memstage/memsys.cpp memstage/cache.cpp memstage/mmu.cpp writeback/writeback.cpp -o vm

This produces an executable named `vm`. 

## Run
    ./vm -i path/to/program.elf

The virtual machine runs until the program calls exit, or until every HART is stopped or parked. The program's output goes to stdout, and the exit code of the virtual machine is the code the program gave to exit (the host keeps the low 8 bits).

All the Part VI options (caches, TLB) work as before. Standard input is only read by the getchar system call.

## Clean
    make clean

This removes the object files, dependency files, and the vm executable.

### Known limitations and probably future fixes
- The clock is not slowed to -hz. The write-up says latency does not have to be simulated, so the machine runs as fast as the host.
- Speed. Six barrier arrivals per tick for 5 x HARTs threads is the main cost. 
- Only the writeback side effects are ordered by HART id. Memory accesses of different HARTs in the same tick are ordered by the Part VI locks, so two HARTs that race on the same address without an AMO can see a different order from one run to the next. AMO results are exact.
- The exit code when some HARTs stopped and others faulted is 1. 
- A HART that is woken by start_hart does not clear any stale state other than the PC, SATP, a3 and the parked flag. Its pipeline was already fetching bubbles.
- The accessed and dirty bits of a PTE are not checked (Part VI).