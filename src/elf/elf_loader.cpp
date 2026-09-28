#include "elf_loader.hpp"
// #include "../registers/registers.hpp"
#include <vector>
#include <fstream>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace std;

// functions to parse the different data types in the elf header
uint16_t readTwoBytes(const uint8_t* fileHeaderBytes, size_t offset) {
    // so given the elf header as fileHeaderBytes. we're going to use a pointer to access it.
    // we set the pointer to be 8 bits, so that it knows to do pointer arithmetic by a byte.

    // so first we get the least significant byte because it is in little eidan.
    // then we cast it to uint16_t since that is 16 bits or 2 bytes.
    // then we grab the next byte and then we cast it so that it can hold the upper 8 bits
    // then shift it by 8 bits so we can build the more significant bytes.
    // and then finally we OR them to build the value.
    return static_cast<uint16_t>(fileHeaderBytes[offset]) | (static_cast<uint16_t>(fileHeaderBytes[offset + 1]) << 8);
}

uint32_t readFourBytes(const uint8_t* fileHeaderBytes, size_t offset) {
    // reading four bytes or 32 bits follows the same logic as readTwoBytes().
    return static_cast<uint32_t>(fileHeaderBytes[offset]) | 
        (static_cast<uint32_t>(fileHeaderBytes[offset + 1]) << 8) |
        (static_cast<uint32_t>(fileHeaderBytes[offset + 2]) << 16) |
        (static_cast<uint32_t>(fileHeaderBytes[offset + 3]) << 24);
}

void parseElfHeader(const vector<uint8_t>& file_bytes, ElfHeader& header) {
    if (file_bytes.size() < 52) {
        throw std::runtime_error("File too small to contain a valid ELF header.");
    }
    // along with the previous check,
    // there are four checks we need to perform before populating the struct.

    // since e_ident is an array, it is technically a pointer thus we can use memcpy to just copy the bytes.
    memcpy(header.e_ident, &file_bytes[0], 4);
    // check e_ident
    if (header.e_ident[0] != 0x7f || header.e_ident[1] != 'E' ||
        header.e_ident[2] != 'L'  || header.e_ident[3] != 'F') {
        throw std::runtime_error("Not a valid ELF file");
    }

    // load the value and make sure it is 32 bit.
    header.e_bitsize = file_bytes[4];
    if (header.e_bitsize != 1) {
        // 0 = none, 1 = 32-bit, 2 = 64-bit
        throw std::runtime_error("Not 32-bit. Needs to be 32-bit.");
    }

    // load the value and make sure it is little eidan.
    header.e_endian = file_bytes[5];
    if (header.e_endian != 1) {
        throw std::runtime_error("Not little-endian.");
    }

    header.e_osabi = file_bytes[7];

    // skip the padding since it provides no additional information.

    // .data() returns a pointer to the memory array used by the vector.
    // so it would give us the pointer to the very first element.
    header.e_type = readTwoBytes(file_bytes.data(), 16);
    // check e_type
    if (header.e_type != 2) {
        throw std::runtime_error("Not executable. Needs to be executable.");
    }

    header.e_machine = readTwoBytes(file_bytes.data(), 18);
    // check e_machine
    if (header.e_machine != 243) {
        throw std::runtime_error("Not a RISC-V binary.");
    }

    header.e_version = readFourBytes(file_bytes.data(), 20);
    header.e_entry = readFourBytes(file_bytes.data(), 24);
    header.e_phoff = readFourBytes(file_bytes.data(), 28);
    header.e_shoff = readFourBytes(file_bytes.data(), 32);
    header.e_flags = readFourBytes(file_bytes.data(), 36);
    header.e_ehsize = readTwoBytes(file_bytes.data(), 40);
    header.e_phentsize = readTwoBytes(file_bytes.data(), 42);
    header.e_phnum = readTwoBytes(file_bytes.data(), 44);
    header.e_shentsize = readTwoBytes(file_bytes.data(), 46);
    header.e_shnum = readTwoBytes(file_bytes.data(), 48);
    header.e_shstrndx = readTwoBytes(file_bytes.data(), 50);

    return;
}

vector<uint8_t> readElfFileBytes(const string& path) {
    // tells how to open it.
    // ios = input output stream
    // binary = read as bytes otherwise it will try to read as standard text.
    // ate = move file pointer to the end of the file.
    ifstream file(path, ios::binary | ios::ate);
    if (!file.is_open()) {
        throw std::runtime_error("Could not open file: " + path);
    }
    streamsize size = file.tellg();

    // move file pointer back to the beginning.
    file.seekg(0, ios::beg);

    vector<uint8_t> buffer(static_cast<size_t>(size));

    // need the reinterpret_cast<char*> to prevent compiler warning
    // essentially grabbing the 52 bytes and then reading it into our buffer.
    if (!file.read(reinterpret_cast<char*>(buffer.data()), size)) {
        throw std::runtime_error("Failed to read file: " + path);
    }

    return buffer;
}

ProgramHeader populateProgramHeader(const vector<uint8_t>& file_bytes, size_t offset) {
    ProgramHeader programHeader;

    // .data() grabs the pointers to the first index in memory.
    programHeader.p_type   = readFourBytes(file_bytes.data(), offset + 0);
    programHeader.p_offset = readFourBytes(file_bytes.data(), offset + 4);
    programHeader.p_vaddr  = readFourBytes(file_bytes.data(), offset + 8);
    programHeader.p_paddr  = readFourBytes(file_bytes.data(), offset + 12);
    programHeader.p_filesz = readFourBytes(file_bytes.data(), offset + 16);
    programHeader.p_memsz  = readFourBytes(file_bytes.data(), offset + 20);
    programHeader.p_flags  = readFourBytes(file_bytes.data(), offset + 24);
    programHeader.p_align  = readFourBytes(file_bytes.data(), offset + 28);
    return programHeader;
}

vector<ProgramHeader> parseProgramHeaders(const vector<uint8_t>& file_bytes, const ElfHeader& header) {
    vector<ProgramHeader> headers;
    for (uint16_t i = 0; i < header.e_phnum; i++) {
        size_t entry_offset = header.e_phoff + (i * header.e_phentsize);

        if (header.e_phentsize != 32) {
            throw std::runtime_error("Program header size not 32 bytes");
        }

        // so we perform a bound check to make sure this whole entry fits inside the file and or program header is valid.
        if (entry_offset + header.e_phentsize > file_bytes.size()) {
            throw std::runtime_error("Program header entry out of bounds");
        }

        headers.push_back(populateProgramHeader(file_bytes, entry_offset));
    }
    return headers;
}

// load the program headers that are meant to be loaded and then zero fills.
void loadSegments(const vector<uint8_t>& file_bytes, const vector<ProgramHeader>& programHeaders, Memory& memory) {
    for (const ProgramHeader& ph : programHeaders) {
        if (ph.p_type != 1) {
            // not PT_LOAD, therefore we can skip
            continue; 
        }

        if (ph.p_filesz > ph.p_memsz) {
            throw std::runtime_error("p_filesz exceeds p_memsz - malformed segment");
        }
        // check if this segment fit in the file
        if (ph.p_offset + ph.p_filesz > file_bytes.size()) {
            throw std::runtime_error("Segment reads past end of file");
        }
        // check if the segment can fit in RAM
        if ((ph.p_vaddr) + ph.p_memsz > memory.size()) {
            throw std::runtime_error("Segment exceeds configured RAM size");
        }

        // copy exactly p_filesz bytes from file offset, p_offset, to memory address, p_vaddr.
        for (uint32_t i = 0; i < ph.p_filesz; i++) {
            memory.writeByte(ph.p_vaddr + i, file_bytes[ph.p_offset + i]);
        }

        //  then we zero-fill the remaining p_memsz - p_filesz bytes.
        // filesz is usually smaller than memsz so we pick up from the end of filesz and continue padding it out with zeroes.
        for (uint32_t i = ph.p_filesz; i < ph.p_memsz; i++) {
            memory.writeByte(ph.p_vaddr + i, 0);
        }
    }
    return;
}

// sets the pc for all the harts to be the entry point.
void setEntryPoint(std::vector<Hart>& harts, const ElfHeader& header) {
    for (Hart& hart : harts) {
        hart.pc = header.e_entry;
    }
}