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
#include "execute/execute.hpp"
#include "memstage/mmu.hpp"
#include "memstage/memsys.hpp"
#include "memstage/memstage.hpp"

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
        Mmu mmu(harts[0], memory, config);
        FetchStage fetch(harts[0], memory, bp, mmu);
        for (int i = 0; i < 4; i++) {
            fetch.rising_edge();
            fetch.falling_edge(false);
            cout << "inst = 0x" << hex << fetch.output().inst << " pc = 0x" << harts[0].pc << dec << endl;
        }
        cout << "instret = " << harts[0].getCSRregister(0xC02) << endl;   // expect 4

        /* PART 4: Decode Stage */

        // Restart at the entry point and run fetch + decode together.
        // Rising edges first (each stage reads only the "current" latches), then falling edges.
        harts[0].pc = header.e_entry;
        FetchStage fetch4(harts[0], memory, bp, mmu);
        DecodeStage decode(harts[0], config);
        cout << "\nPart IV: fetch + decode" << endl;
        for (int i = 0; i < 4; i++) {
            decode.rising_edge(fetch4.output());
            fetch4.rising_edge();
            decode.falling_edge();
            fetch4.falling_edge(false);

            const Instruction& d = decode.output();
            cout << "cycle " << i << ": inst=0x" << hex << d.inst << " pc=0x" << d.pc
                 << " left=0x" << d.left << " right=0x" << d.right << " disp=0x" << d.disp
                 << dec << " rd=" << int(d.rd) << " aluop=" << int(d.aluop)
                 << " memop=" << int(d.memop) << endl;
        }

        /* PART 5: Execute Stage */

        // Restart at entry point and run full pipeline: fetch + decode + execute together.
        // On the rising edge, all stages read their input latches simultaneously.
        // Stall and branch misprediction signals are evaluated before triggering the falling edge.
        harts[0].pc = header.e_entry;
        FetchStage fetch5(harts[0], memory, bp, mmu);
        DecodeStage decode5(harts[0], config);
        
        // Mock WB stage latch and EX/MEM stage latch to handle downstream forwarding and commits
        Instruction memwb_latch;
        Instruction exmem_latch;
        ExecuteStage execute5(harts[0], bp, memwb_latch);

        cout << "\nPart V: fetch + decode + execute" << endl;
        for (int i = 0; i < 6; i++) {
            // Rising edge: all stages evaluate based on current latches
            decode5.setWriteback(&memwb_latch);
            execute5.rising_edge(decode5.output());
            decode5.rising_edge(fetch5.output());
            fetch5.rising_edge();

            // Inter-stage pipeline control signal checks
            bool redirect = execute5.redirecting();
            uint32_t redirectTarget = execute5.redirectTarget();
            bool stall = decode5.stalled() && !redirect;

            // Falling edge: stages latch next states and handle squashes / stalls
            execute5.falling_edge();
            decode5.falling_edge(redirect);
            fetch5.falling_edge(stall, redirect, redirectTarget);

            // Shift downstream pipeline latches and commit Writeback to register file
            memwb_latch = exmem_latch;
            exmem_latch = execute5.output();
            if (memwb_latch.rd != 0) {
                harts[0].registers.write(memwb_latch.rd, memwb_latch.result);
            }

            const Instruction& ex = execute5.output();
            cout << "cycle " << i << ": inst=0x" << hex << ex.inst << " pc=0x" << ex.pc
                 << " result=0x" << ex.result << " left=0x" << ex.left << " right=0x" << ex.right
                 << dec << " rd=" << int(ex.rd) << " aluop=" << int(ex.aluop);
            if (stall) cout << " [STALL]";
            if (redirect) cout << " [REDIRECT to 0x" << hex << redirectTarget << dec << "]";
            cout << endl;
        }


        /* PART 6: Memory Stage */

        // Fresh HART so Part V's mock register writes don't leak in. Full 4-stage pipeline with a mock writeback.
        Hart hart6(config, 0);
        hart6.pc = header.e_entry;
        BranchPredictor bp6(config.bp, config.bpD);
        Mmu mmu6(hart6, memory, config);
        MemSystem memsys(memory, config);
        FetchStage fetch6(hart6, memory, bp6, mmu6);
        DecodeStage decode6(hart6, config);
        MemStage mem6(hart6, memsys, mmu6);
        // execute and decode forward from the real MEM/WB latch (the memory stage's output)
        ExecuteStage execute6(hart6, bp6, mem6.output());
        decode6.setWriteback(&mem6.output());

        cout << "\nPart VI: fetch + decode + execute + memory (first 200 cycles)" << endl;
        uint32_t stallCycles = 0;
        for (int i = 0; i < 200; i++) {
            // rising edge: every stage reads only "current" latches
            mem6.rising_edge(execute6.output());
            execute6.rising_edge(decode6.output());
            decode6.rising_edge(fetch6.output());
            fetch6.rising_edge();

            bool memFault = mem6.faulted();
            bool memStall = mem6.stalled();
            if (memStall) {
                stallCycles++;
            }
            bool redirect = execute6.redirecting() && !memFault && !memStall;
            bool loadUse = decode6.stalled() && !redirect;

            // writeback (falling edge): the instruction in the MEM/WB latch writes the register file
            const Instruction& wb = mem6.output();
            if (wb.rd != 0) {
                hart6.registers.write(wb.rd, wb.result);
            }

            // falling edges. fetch/decode/execute first, memory last (its fault parks the HART).
            if (memFault) {
                // a fault squashes everything younger and leaves the PC on the faulting instruction
                execute6.falling_edge(false, true);
                decode6.falling_edge(true);
                fetch6.falling_edge(false, true, mem6.faultPC());
            } else {
                execute6.falling_edge(memStall);
                decode6.falling_edge(redirect, memStall);
                fetch6.falling_edge(loadUse || memStall, redirect, execute6.redirectTarget());
            }
            mem6.falling_edge();

            const Instruction& m = mem6.output();
            if (m.memop != 0 || (m.ctrl & CTRL_AMO)) {
                cout << "cycle " << i << ": MEM inst=0x" << hex << m.inst << " pc=0x" << m.pc
                     << " result=0x" << m.result << dec << " rd=" << int(m.rd) << endl;
            }
            if (i == 199 || hart6.parked) {
                cout << "memory stall cycles: " << stallCycles << endl;
                for (uint32_t lvl = 1; lvl <= memsys.levels(); lvl++) {
                    const Cache* c = memsys.cache(0, lvl);
                    cout << "L" << lvl << ": hits=" << c->hits() << " misses=" << c->misses() << endl;
                }
            }
            if (hart6.parked) {
                cout << "cycle " << i << ": HART parked, reason=" << int(hart6.parkReason)
                     << " pc=0x" << hex << hart6.pc << dec << endl;
                break;
            }
        }

    } catch (const std::exception& e) {
        cerr << "Error: " << e.what() << endl;
        return 1;
    }

    return 0;
}