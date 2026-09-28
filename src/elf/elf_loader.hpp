#ifndef ELF_LOADER_HPP
#define ELF_LOADER_HPP

#include <cstddef>
#include <cstdint>
#include <vector>
#include <string>
#include "../memory/memory.hpp"
#include "../registers/registers.hpp"

// should be 52 bytes, and little eidan
struct ElfHeader {
    uint8_t  e_ident[4];    // [0] = 0x7f, [1] = 69, [2] = 76, [3] = 70 (spells \x7fELF).
    uint8_t  e_bitsize;     // 0 = none, 1 = 32-bit, 2 = 64-bit
    uint8_t  e_endian;      // 0 = none, 1 = little-endian, 2 = big-endian
    // uint8_t  e_filever;  // Ignore
    uint8_t  e_osabi;       // Must be == 0.
    // uint8_t  e_abiver;   // Ignore
    // uint8_t e_padding;   // Ignore; padding
    uint16_t e_type;        // 0 = none, 1 = relocatable, 2 = executable, 3 = shared object
    uint16_t e_machine;     // The machine target for this file. 243 = RISC-V
    uint32_t e_version;     // Must be == 1.
    uint32_t e_entry;       // The memory address of the starting instruction.
    uint32_t e_phoff;       // Program header offset from the top of the file.
    uint32_t e_shoff;       // Section header offset from the top of the file.
    uint32_t e_flags;       // Flags regarding the ELF file.
    uint16_t e_ehsize;      // The size of the ELF header in bytes.
    uint16_t e_phentsize;   // Program header entry size.
    uint16_t e_phnum;       // Number of program headers in the file.
    uint16_t e_shentsize;   // Section header entry size.
    uint16_t e_shnum;       // Number of section headers in the file.
    uint16_t e_shstrndx;    // The index of the string section of the section header.
};

// helper functions to parse the different fields/attributes/members in the elf header
uint16_t readTwoBytes(const uint8_t* fileHeaderBytes, size_t offset);
uint32_t readFourBytes(const uint8_t* fileHeaderBytes, size_t offset);

// function to call the helper functions to parse the elf header.
void parseElfHeader(const std::vector<uint8_t>& file_bytes, ElfHeader& header);
// function to open the file and read it into our buffer. After being read, it needs to be parsed.
std::vector<uint8_t> readElfFileBytes(const std::string& path);

struct ProgramHeader {
    uint32_t p_type;        // Segment type
    uint32_t p_offset;      // The offset from the start of the file where the program data is located.
    uint32_t p_vaddr;       // The virtual address where this data will be in memory.
    uint32_t p_paddr;       // The physical address where this data will be in memory (typically ignored).
    uint32_t p_filesz;      // Size of the data in the file.
    uint32_t p_memsz;       // Size of the data in memory.
    uint32_t p_flags;       // Flags about the section, including read, write, and execute permissions.
    uint32_t p_align;       // The alignment of this section.
};

// actually filling the content
ProgramHeader populateProgramHeader(const std::vector<uint8_t>& file_bytes, size_t offset);
// finding the program headers to parse
std::vector<ProgramHeader> parseProgramHeaders(const std::vector<uint8_t>& file_bytes, const ElfHeader& header);

// this loads the program headers that should be loaded so it goes through the filters and doesn't load any malformed
// program headers, etc.
void loadSegments(const std::vector<uint8_t>& file_bytes, const std::vector<ProgramHeader>& programHeaders, Memory& memory);

// sets the pc for all the harts to be the entry point.
void setEntryPoint(std::vector<Hart>& harts, const ElfHeader& header);


#endif