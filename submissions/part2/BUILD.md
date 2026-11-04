# BUILD.md

## File locations
In this document /project would mean the directory that holds main.cpp and the makefile.

File	        Location
main.cpp	    /project/main.cpp
elf_loader.cpp	/project/elf/elf_loader.cpp
elf_loader.hpp	/project/elf/elf_loader.hpp
memory.cpp	    /project/memory/memory.cpp
memory.hpp	    /project/memory/memory.hpp
makefile	    /project/makefile

The Part I files in /project/config/, /project/registers/, and /project/sign_extend.hpp are unchanged for Part II and are the same as my Part I submission.

# Changes to Part I files

memory.hpp and memory.cpp were changed in two ways. The uint64_t sizes were changed to uint32_t (following the TA's guidance that nothing will overflow a 32-bit value), and a new Memory::dumpToFile(const std::string&) function was added. It writes the entire RAM allocation to a binary file so that the memory image after loading can be compared byte for byte against the reference dump made by viewelf. main.cpp was extended with the Part II section and now wraps the whole program in a try/catch. The makefile was updated to compile and link elf/elf_loader.cpp.

## Requirements
- g++ with C++23 support 

## Build
From the project root which should be where main exists:
    make

Or you can run the command manually with: 
    g++ -std=c++23 -Wall -Wextra main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp elf/elf_loader.cpp -o vm

This produces an executable named `vm`.

## Clean
    make clean