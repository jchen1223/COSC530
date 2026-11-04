# README.3.md

## File locations
In this document, /project means the directory that holds main.cpp and the makefile.

| File                  | Location                                    |
| --------------------- | ------------------------------------------- |
| main.cpp              | /project/main.cpp                           |
| fetch.hpp             | /project/fetch/fetch.hpp                    |
| fetch.cpp             | /project/fetch/fetch.cpp                    |
| branchpredictor.hpp   | /project/branchpredictor/branchpredictor.hpp |
| branchpredictor.cpp   | /project/branchpredictor/branchpredictor.cpp |
| pipeline.hpp          | /project/pipeline/pipeline.hpp              |
| registers.hpp / .cpp  | /project/registers/                         |
| memory.hpp / .cpp     | /project/memory/                            |
| elf_loader.hpp / .cpp | /project/elf/                               |
| config.hpp / .cpp     | /project/config/                            |
| sign_extend.hpp       | /project/sign_extend.hpp                    |
| makefile              | /project/makefile                           |

## Changes to earlier parts
- **registers/registers.hpp** now has a ParkReason enum and, inside Hart, a parked flag, a parkReason field, and a park() function. The fetch stage uses these to park a HART when an instruction fetch faults.
- **main.cpp** was extended with a Part III section that builds one BranchPredictor and one FetchStage for HART 0 and runs four fetch cycles as a demonstration and also to test if it work as intended.
- **makefile** now compiles fetch/fetch.cpp and branchpredictor/branchpredictor.cpp and generates header dependency files (-MMD -MP). This is because I was running into some header issues.
- The memory, ELF loader, and configuration files are unchanged from Part II.

## Requirements
- g++ with C++23 support

## Build
From the project root (so the directory that holds main.cpp and the makefile):

    make

Or compile manually with:

    g++ -std=c++23 -Wall -Wextra main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp elf/elf_loader.cpp fetch/fetch.cpp branchpredictor/branchpredictor.cpp -o vm

This produces an executable named `vm`.

## Run
    ./vm -i path/to/stdio.elf

Some configuration notes, -bpD 3 sets the default branch prediction to strongly taken, and -bp 0 disables branch prediction.

The Part III demo prints the configuration and the ELF load information from earlier parts, then runs four fetch cycles for HART 0. For stdio.elf the expected output is:

    inst = 0xfe117 pc = 0x24f4
    inst = 0xb1010113 pc = 0x24f8
    inst = 0x1197 pc = 0x24fc
    inst = 0xf018193 pc = 0x2500
    instret = 4

Each line shows the instruction word that was fetched (hex, no leading zeros) and the PC after that cycle. mydump.bin is also written to the working directory by the Part II code, and the fetched words can be compared against it with xxd -s 0x24f0 -l 16 mydump.bin.

## Clean
    make clean

This removes the object files, dependency files, and the vm executable.

## Notes
- SV32 address translation is not implemented yet, so a fetch while satp.MODE = 1 parks the HART with ParkReason::InstrPageFault.
- Branch and jump detection in fetch is a placeholder for this checkpoint, so the PC always advances by 4.