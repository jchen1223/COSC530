/*
* Jeffrey Chen
* 9/20/2026
* Driver code or entry point since all the files are their own dependent file and have no entry point. 
* This runs to show that things work and it compiles fine.
*/

#include <fstream>
#include <iostream>
#include <iomanip>
#include <vector>
#include "config/config.hpp"
#include "registers/registers.hpp"
#include "memory/memory.hpp"
#include "sign_extend.hpp"
#include "elf/elf_loader.hpp"
#include "fetch/fetch.hpp"
#include "branchpredictor/branchpredictor.hpp"
#include "decode/decode.hpp"

using namespace std;

int main(int argc, char** argv) {
    try {
        /* PART 1*/
        // Parse configuration flags
        Config config = parseConfig(argc, argv);

        // Initialize Memory using config.mem size
        Memory memory(config.mem);

        // Initialize Harts using config and ID
        vector<Hart> harts;
        for (uint32_t i = 0; i < config.harts; i++) {
            Hart hart(config, i);
            harts.push_back(hart);
        }

        printConfig(config);
        cout << endl;

        cout << "VM Initialized successfully with " << harts.size() << " hart and " << memory.size() << " bytes of RAM." << endl;

        // testing time
        // cout << harts[0].getCSRregister(0xC81) << " " << harts[0].getCSRregister(0xC01) << endl;

        // testing sign_extend.hpp
        uint32_t test = 0xFFF;
        uint32_t extended = signExtend(test, 11);
        cout << "signExtend(0x" << hex << test << ", sign bit 11) = 0x" << extended << dec << endl;
        cout << endl;

        /* PART 2 */
 
        vector<uint8_t> fileBuffer = readElfFileBytes(config.elf_file);
        ElfHeader header;
        parseElfHeader(fileBuffer, header);

        cout << "e_entry  = 0x" << hex << header.e_entry << endl;
        cout << "e_phoff  = 0x" << hex << header.e_phoff << endl;
        cout << "e_phnum  = " << dec << header.e_phnum << endl;

        vector<ProgramHeader> programHeaders = parseProgramHeaders(fileBuffer, header);
        if (programHeaders.empty()) {
            throw std::runtime_error("ELF has zero program headers");
        }

        // print the unfiltered program headers
        /*
        for (size_t i = 0; i < programHeaders.size(); i++) {
            const ProgramHeader& ph = programHeaders[i];
            cout << "PH[" << i << "] p_type=" << ph.p_type
                << " p_offset=0x" << hex << ph.p_offset
                << " p_vaddr=0x" << ph.p_vaddr
                << " p_filesz=" << dec << ph.p_filesz
                << " p_memsz=" << ph.p_memsz << endl;
        }
        */

        loadSegments(fileBuffer, programHeaders, memory);

        // print the filtered program headers
        for (size_t i = 0; i < programHeaders.size(); i++) {
            const ProgramHeader& ph = programHeaders[i];
            cout << "PH[" << i << "] " << (ph.p_type == 1 ? "LOAD " : "SKIP ")
                << "p_type=" << ph.p_type
                << " p_offset=0x" << hex << ph.p_offset
                << " p_vaddr=0x" << ph.p_vaddr
                << " p_filesz=" << dec << ph.p_filesz
                << " p_memsz=" << ph.p_memsz << endl;
        }

        memory.dumpToFile("mydump.bin");
        setEntryPoint(harts, header);

        /* PART 3: Fetch Stage */
        
        BranchPredictor bp(config.bp, config.bpD);
        FetchStage fetch(harts[0], memory, bp);
        for (int i = 0; i < 4; i++) {
            fetch.rising_edge();
            fetch.falling_edge();
            cout << "inst = 0x" << hex << fetch.output().inst << " pc = 0x" << harts[0].pc << dec << endl;
        }
        cout << "instret = " << harts[0].getCSRregister(0xC02) << endl;   // expect 4

        /* PART 4: Decode Stage */

        // Restart at the entry point and run fetch + decode together.
        // Rising edges first (each stage reads only the "current" latches), then falling edges.
        harts[0].pc = header.e_entry;
        FetchStage fetch4(harts[0], memory, bp);
        DecodeStage decode(harts[0], config);
        cout << "\nPart IV: fetch + decode" << endl;
        for (int i = 0; i < 4; i++) {
            decode.rising_edge(fetch4.output());
            fetch4.rising_edge();
            decode.falling_edge();
            fetch4.falling_edge();

            const Instruction& d = decode.output();
            cout << "cycle " << i << ": inst=0x" << hex << d.inst << " pc=0x" << d.pc
                 << " left=0x" << d.left << " right=0x" << d.right << " disp=0x" << d.disp
                 << dec << " rd=" << int(d.rd) << " aluop=" << int(d.aluop)
                 << " memop=" << int(d.memop) << endl;
        }

    } catch (const std::exception& e) {
        cerr << "Error: " << e.what() << endl;
        return 1;
    }

    return 0;
}