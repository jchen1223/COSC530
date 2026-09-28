# RUBRIC.2.md — Part II: Executable and Linkable Format (ELF)

## Files referenced in this write-up

* elf/elf_loader.hpp
* elf/elf_loader.cpp
* main.cpp
* memory/memory.hpp, memory/memory.cpp (Part I files, updated for Part II with a new dumpToFile() function and a change from uint64_t to uint32_t)
* config/config.hpp config/config.cpp (also changed all uint64_t to uint32_t)

---

## Score Summary

| Category                        | Max      | Self-Assessed |
| ------------------------------- | -------- | ------------- |
| A — Build and Structure         | 0.5      | 0.5           |
| B — ELF Header Parsing          | 2.5      | 2.5           |
| C — Program Header Parsing      | 2.0      | 2.0           |
| D — Segment Loading & Zero-Fill | 3.0      | 3.0           |
| E — Entry Point                 | 1.0      | 1.0           |
| F — Robustness & Endianness     | 1.0      | 1.0           |
| **Total**                       | **10.0** | **10.0**      |

---

## Category A — Build and Structure (0.5 pts)

**Justification:** All Part II logic, including ELF header parsing, program header parsing, segment loading, and entry point setting, is implemented in its own dedicated files, elf/elf_loader.hpp and elf/elf_loader.cpp, which are kept separate from all Part I files (config/, registers/, and memory/). main.cpp includes the loader at main.cpp:16 (#include "elf/elf_loader.hpp") and begins using it at main.cpp:52. The project compiles cleanly with the provided Makefile using g++ -std=c++23 -Wall -Wextra with zero compiler warnings, and no external libraries are used beyond the C++ standard library.

---

## Category B — ELF Header Parsing and Validation (2.5 pts)

**Justification:** The file is read by readElfFileBytes() in elf_loader.cpp:93-116, which opens the ELF file in binary mode, checks is_open() at elf_loader.cpp:99-101 and throws a std::runtime_error if the file is missing or unreadable. This verifies that the read() call succeeded at elf_loader.cpp:111-113, and returns the entire file as a vector<uint8_t>. The parsed values are stored in the ElfHeader struct at elf_loader.hpp:12-33, which uses fixed-width types (uint8_t, uint16_t, and uint32_t) for every field. The fields the specification marks as "Ignore" (e_filever and e_abiver) and the padding bytes are not stored because Part II does not need them; I left them in the struct as comments so the full Table 3 layout is still visible and because it's pleasant on the eyes.

Multi-byte fields are then assembled by the readTwoBytes() (elf_loader.cpp:12-22) and readFourBytes() (elf_loader.cpp:24-30) functions. Each one casts the individual bytes to the wider type, shifts every byte after the first into its place, and combines them with the bitwise OR operator, so the result does not depend on the byte order of the host machine.

parseElfHeader() in elf_loader.cpp:32-91 reads every field at the exact byte offset given in Table 3 and validates the file as it goes. A size guard at elf_loader.cpp:33-35 rejects any file shorter than 52 bytes before anything is indexed. The e_ident bytes at offsets 0 through 3 are copied at elf_loader.cpp:40 and each byte is compared against 0x7f, 'E', 'L', and 'F' at elf_loader.cpp:42-45. The 32-bit check on e_bitsize (offset 4, must equal 1) is at elf_loader.cpp:48-52, the executable check on e_type (offset 16, must equal 2) is at elf_loader.cpp:66-70, and the RISC-V check on e_machine (offset 18, must equal 243) is at elf_loader.cpp:72-76. I also validate e_endian (offset 5, must equal 1) at elf_loader.cpp:55-58. This is not one of the four checks named in the rubric, but the loader's byte assembly assumes little-endian input, so a big-endian file would otherwise be accepted and silently misread and because the write up stated we are wriing little eidan along with some other stuff so why not include it. The remaining fields (e_version, e_entry, e_phoff, e_shoff, e_flags, e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, and e_shstrndx) are read at their documented offsets in elf_loader.cpp:78-88. I decided that I liked the design of reading it and then checking it instead of jumping around the bytes to read things immediately. It's probably more inefficient but I think it's nicer to read when you don't jump around everywhere. Anyways, every failed check throws a std::runtime_error with a message specific to that check.

---

## Category C — Program Header Table Parsing (2.0 pts)

**Justification:** The ProgramHeader struct at elf_loader.hpp:44-53 holds all eight fields from Table 4 as uint32_t, matching the 32-bit ELF layout. populateProgramHeader() in elf_loader.cpp:118-131 reads one entry by calling readFourBytes() at offsets 0, 4, 8, 12, 16, 20, 24, and 28 from the start of that entry, so p_flags is correctly read at offset 24 as in the 32-bit layout.

parseProgramHeaders() in elf_loader.cpp:133-150 iterates exactly header.e_phnum entries (the loop at elf_loader.cpp:135) and computes each entry's location as header.e_phoff + (i * header.e_phentsize) at elf_loader.cpp:136, so it seeks to e_phoff and uses the file's own entry size as the stride rather than a hardcoded value. The loader also requires e_phentsize to equal 32, the ELF32 program header size, and throws otherwise (elf_loader.cpp:138-140). I did this so that we can make sure we're adding 32 bytes. Anyways, before each entry is read, the bounds check at elf_loader.cpp:143-145 confirms the whole entry lies inside the file and throws if it does not.

The p_type == PT_LOAD (1) filter is applied in loadSegments() at elf_loader.cpp:155-158 rather than inside parseProgramHeaders(). parseProgramHeaders() intentionally returns every entry, including the non-loadable ones, so the whole table can be inspected and compared against viewelf; this is so that I can use it as a debugger too. More importantly, the decision about which segments are actually loaded is made at the point of use in Category D.

---

## Category D — Segment Loading and Zero-Fill (3.0 pts)

**Justification:** loadSegments() in elf_loader.cpp:153-184 walks every program header in file order. It skips any entry whose p_type is not 1 (elf_loader.cpp:155-158), rejects a segment where p_filesz exceeds p_memsz because a segment cannot need more bytes from the file than it occupies in memory (elf_loader.cpp:160-162), and then checks that the segment's file data lies inside the file buffer (elf_loader.cpp:164-166) and that its memory range fits inside the configured RAM size (elf_loader.cpp:168-170). Each of these checks throws a std::runtime_error instead of continuing.

For a valid loadable segment, the loop at elf_loader.cpp:173-175 copies exactly p_filesz bytes (never p_memsz) from file offset p_offset to memory address p_vaddr, one byte at a time through Memory::writeByte(). The loop at elf_loader.cpp:179-181 then explicitly writes zeros for the remaining p_memsz - p_filesz bytes, which is how .bss is created. The explicit zero-fill is necessary because Memory deliberately leaves RAM uninitialized at construction: the constructor at memory.cpp:14 allocates with new uint8_t[size] and no value initialization, as the Part I specification requires. Memory::writeByte() (memory.cpp:37-42) provides a second layer of protection by throwing std::out_of_range on any write past the end of RAM.

---

## Category E — Entry Point (1.0 pts)

**Justification:** setEntryPoint() in elf_loader.cpp:187-191 loops over every Hart in the machine's vector<Hart> and assigns hart.pc = header.e_entry (elf_loader.cpp:189), so every HART, not only HART 0, starts at the ELF entry point as the specification requires. It is called at main.cpp:91, after loadSegments() has returned at main.cpp:77, so the entry point is only set once all segments are in memory.

---

## Category F — Robustness and Endianness (1.0 pts)

**Justification:** Every multi-byte field in both ElfHeader and ProgramHeader is read through readTwoBytes() (elf_loader.cpp:12-22) or readFourBytes() (elf_loader.cpp:24-30), which assemble the value byte by byte instead of relying on the host's native byte order, so the loader is correct on any host. The only field not handled this way is e_ident, which is four independent signature bytes rather than a multi-byte integer and is therefore compared byte by byte in file order (elf_loader.cpp:40-45).

Malformed input is rejected by throwing a std::runtime_error, and main.cpp wraps all of Part I and Part II in a single try block (main.cpp:21) whose handler at main.cpp:95-98 prints Error: <message> to stderr and returns 1. This means every failure stops the program early with a clear message instead of causing a crash later. The individual guards are: a missing or unreadable file (elf_loader.cpp:99-101 and elf_loader.cpp:111-113); a file shorter than the 52-byte header (elf_loader.cpp:33-35); a bad magic number, wrong bit size, wrong endianness, wrong file type, or wrong machine (elf_loader.cpp:42-45, 48-52, 55-58, 66-70, and 72-76); a wrong program header entry size or an entry that extends past the end of the file (elf_loader.cpp:138-140 and 143-145); an ELF with no program headers (main.cpp:61-63); and a malformed or oversized segment (elf_loader.cpp:160-170). Any out-of-bounds write that still reached RAM would be stopped by the check in Memory::writeByte() (memory.cpp:38-40).