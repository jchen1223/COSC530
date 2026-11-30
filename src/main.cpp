/*
* Jeffrey Chen
* 9/20/2026
* Driver / entry point for the RV32IMA virtual machine since all the other dependent files have no entry point.
 
* This is the master control program. It reads your command-line settings, loads the RISC-V ELF program into 
* simulated RAM, builds the harts, and drives the clock until the program finishes.

* The project requires every pipeline stage (Fetch, Decode, Execute, Memory, Writeback) to run in its own thread. 
* If the threads ran freely at their own speed, they would overwrite each other's data and produce random bugs.
*
* To keep everything deterministic, all stage threads meet at a single barrier 6 times per clock tick.
*/

#include <atomic>
#include <barrier>
#include <exception>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "config/config.hpp"
#include "registers/registers.hpp"
#include "memory/memory.hpp"
#include "elf/elf_loader.hpp"
#include "fetch/fetch.hpp"
#include "branchpredictor/branchpredictor.hpp"
#include "decode/decode.hpp"
#include "execute/execute.hpp"
#include "memstage/mmu.hpp"
#include "memstage/memsys.hpp"
#include "memstage/memstage.hpp"
#include "writeback/writeback.hpp"

using namespace std;

// Identifies which of the 5 pipeline stages a worker thread is responsible for.
enum Role {
    Fetch,
    Decode,
    Execute,
    Mem,
    Wb
};

// holds the pipeline hazard and control decisions for ONE HART for ONE clock tick.
// in a single-threaded loop these were local booleans, but with 5 threads
// running separately, we compute them once between edges and let the falling-edge
// threads read them safely without race conditions.
struct Control {
    // Memory stage hit a page/access fault so we need to squash younger stages & retry faultPC
    bool memFault = false;     
    uint32_t faultPC = 0;

    // memory stage is waiting on a cache miss so we freeze Fetch, Decode, and Execute
    bool memStall = false;     
    // execute caught a mispredicted branch or jump so we squash IF/ID & jump to redirectPC
    bool redirect = false;     
    uint32_t redirectPC = 0;

    // decode needs data from a LOAD/AMO still in Execute so stall Fetch/Decode by 1 clock cycle.
    bool loadUse = false;      
    // serializing squash so we need to drop the instruction fetched behind an ECALL or CSR op
    bool kill = false;         
    uint32_t killPC = 0;
};

// bundles every hardware component that belongs to a single HART or a CPU core.
// each HART has its own registers, PC, MMU/TLB, branch predictor, and 5 pipeline stages.
// grouping them into one struct keeps multi-HART setup clean.
struct HartPipe {
    Hart hart;
    BranchPredictor bp;
    Mmu mmu;
    FetchStage fetch;
    DecodeStage decode;
    MemStage mem;
    ExecuteStage execute;
    WritebackStage wb;
    Control ctl;

    // builds all components of one HART and wires their references together.
    // stages need to read each other's output latches
    // e.g. Execute forwards results from Mem's output latch, and Decode bypasses from Mem's output latch
    // Every HART also starts with its PC set to e_entry.
    HartPipe(const Config& cfg, uint32_t id, Memory& memory, MemSystem& sys, Machine& machine, uint32_t entry) :
        hart(cfg, id),
        bp(cfg.bp, cfg.bpD),
        mmu(hart, memory, cfg),
        fetch(hart, memory, bp, mmu),
        decode(hart, cfg),
        mem(hart, sys, mmu),

        // Execute needs MEM/WB latch for data forwarding
        execute(hart, bp, mem.output()),
        wb(hart, id, machine) {

        // all HARTs start executing at the ELF entry point
        hart.pc = entry;
        // decode needs MEM/WB latch to bypass values not yet in registers
        decode.setWriteback(&mem.output());
        // register this HART with the syscall manager
        machine.attach(hart, wb);
    }

    // looks at the state of all 5 stages right after the rising edge and decides how the
    // falling edge should move (or stall/squash) the pipeline.
    void computeControl(const Machine& machine, uint32_t id) {
        ctl = Control{};
        ctl.memFault = mem.faulted();
        ctl.faultPC = mem.faultPC();
        ctl.memStall = mem.stalled();
        ctl.redirect = execute.redirecting() && !ctl.memFault && !ctl.memStall;
        ctl.redirectPC = execute.redirectTarget();
        ctl.loadUse = decode.stalled() && !ctl.redirect;

        const bool ecallAhead = isSerializing(fetch.output()) || isSerializing(decode.output()) || isSerializing(execute.output());
        if (!ctl.memFault && !ctl.memStall && !ctl.redirect && !ctl.loadUse && (ecallAhead || machine.parkPending(id))) {
            // ECALL and CSR instructions don't actually execute until writeback so 3 stages after the fetch
            // if we kept fetching normally behind an ECALL or a CSR write then younger instructions would slip into execute/memory stage
            // before the stop or satp change took effect.

            // thus we need to kill so we can drop the speculative fetch and holds hart.pc at
            // ECALL_PC + 4 until the serializing instruction retires.
            ctl.kill = true;
            ctl.killPC = hart.pc;
        }
    }
};

// thread-safe exception catcher.
void recordThreadError(const exception& e, atomic<bool>& stageFailed, mutex& errMutex, string& errMsg) {
    // if a worker thread throws an uncaught exception, C++ immediately
    // aborts the whole process while other threads hang on the barrier. 
    // this catches any stage error, saves the message safely, and lets the barrier shut down cleanly.

    lock_guard<mutex> lock(errMutex);

    // record the error message 
    if (!stageFailed.exchange(true)) {
        errMsg = e.what();
    }
}

// worker loop executed by every stage thread.
void runStageThread(vector<unique_ptr<HartPipe>>& pipes, uint32_t hartId, Role role, Machine& machine, barrier<>& clock, 
                    atomic<bool>& stageFailed, mutex& errMutex, string& errMsg) {
    
    // Why all threads stay in this loop even when a HART is parked:
    //   std::barrier expects a fixed number of threads (num_harts * 5) every tick. If a
    //   parked HART stopped calling arrive_and_wait(), the remaining active HARTs would
    //   deadlock forever waiting for it. Instead, parked HARTs keep ticking and emit NOPs.
    
    // get the hart.
    HartPipe& p = *pipes[hartId];
    // designate hart 0 as the coordinator.
    bool isCoordinator = (hartId == 0 && role == Fetch);

    while (true) {
        // Rising edge 
        // all 5 stages read stable latches and compute the next state.
        try {
            switch (role) {
                case Fetch:   
                    p.fetch.rising_edge(); 
                    break;
                case Decode:  
                    p.decode.rising_edge(p.fetch.output()); 
                    break;
                case Execute: 
                    p.execute.rising_edge(p.decode.output()); 
                    break;
                case Mem:     
                    p.mem.rising_edge(p.execute.output()); 
                    break;
                case Wb:      
                    p.wb.rising_edge(p.mem.output()); 
                    break;
            }
        } catch (const exception& e) {
            recordThreadError(e, stageFailed, errMutex, errMsg);
        }

        // barrier to collect all the threads.
        clock.arrive_and_wait();

        // end of the rising edge
        // HART 0's Fetch thread services all ECALLs in ascending HART ID order
        // so output and multi-HART races are 100% deterministic, then computes stalls/flushes.
        if (isCoordinator) {
            try {
                machine.serviceSyscalls();
                for (uint32_t i = 0; i < pipes.size(); i++) {
                    pipes[i]->computeControl(machine, i);
                }
            } catch (const exception& e) {
                recordThreadError(e, stageFailed, errMutex, errMsg);
                machine.fail();
            }
        }
        clock.arrive_and_wait();

        // we have to split the falling edges apart so they don't have any race conditions.

        // falling edge 
        // check the execute, decode, and writeback latch.
        try {
            const Control& c = p.ctl;
            switch (role) {
                case Execute:
                    if (c.memFault) {
                        p.execute.falling_edge(false, true);
                    }
                    else { 
                        p.execute.falling_edge(c.memStall);
                    }
                    break;

                case Decode:
                    if (c.memFault) { 
                        p.decode.falling_edge(true);
                    }
                    else { 
                        p.decode.falling_edge(c.redirect, c.memStall);
                    }
                    break;

                case Wb:
                    p.wb.falling_edge();
                    break;

                default: 
                    break;
            }
        } catch (const exception& e) {
            recordThreadError(e, stageFailed, errMutex, errMsg);
        }
        clock.arrive_and_wait();

        // falling edge
        // then we check the fetch stage latch
        // fetch needs to updates the PC and latches next instruction.
        try {
            if (role == Fetch) {
                const Control& c = p.ctl;
                if (c.memFault) {
                    p.fetch.falling_edge(false, true, c.faultPC);
                }
                else if (c.kill) {
                    p.fetch.falling_edge(false, true, c.killPC, true);
                }
                else { 
                    p.fetch.falling_edge(c.loadUse || c.memStall, c.redirect, c.redirectPC);
                }
            }
        } catch (const exception& e) {
            recordThreadError(e, stageFailed, errMutex, errMsg);
        }
        clock.arrive_and_wait();

        // falling edge 
        // memory latches last 
        // if it faults then we park the HART here
        try {
            if (role == Mem) {
                p.mem.falling_edge();
            }
        } catch (const exception& e) {
            recordThreadError(e, stageFailed, errMutex, errMsg);
        }
        clock.arrive_and_wait();

        // end of falling edge 
        // apply queued start_hart / stop_hart state changes so newly woken HARTs begin fetching 
        // cleanly on the next rising edge, and check whether exit was called or all HARTs are now dormant.
        if (isCoordinator) {
            try {
                machine.endOfTick();
                if (stageFailed.load()) {
                    machine.fail();
                }
            } catch (const exception& e) {
                recordThreadError(e, stageFailed, errMutex, errMsg);
                machine.fail();
            }
        }
        clock.arrive_and_wait();

        // then we check if the machine halted() since the flag only flips at the end of the tick
        // every thread sees true on the exact same tick and exits together without hanging.
        if (machine.halted()) {
            return;
        }
    }
}

// program entry point
// it parses configuration, loads the ELF binary, spawns the multithreaded pipeline, and returns the simulated program's exit code.
int main(int argc, char** argv) {
    try {
        // parse command-line switches and optional config file.
        Config config = parseConfig(argc, argv);

        // allocate simulated RAM and load the ELF executable into memory.
        Memory memory(config.mem);
        vector<uint8_t> fileBuffer = readElfFileBytes(config.elf_file);
        ElfHeader header;
        parseElfHeader(fileBuffer, header);
        vector<ProgramHeader> programHeaders = parseProgramHeaders(fileBuffer, header);
        if (programHeaders.empty()) {
            throw std::runtime_error("ELF has zero program headers");
        }
        loadSegments(fileBuffer, programHeaders, memory);

        // build the shared memory/cache hierarchy (MemSystem), the central syscall/HART coordinator (Machine), and one HartPipe per configured HART.
        MemSystem memsys(memory, config);
        Machine machine(config);

        // each stage inside HartPipe stores C++ references pointing to other members of that same HartPipe. 
        // a plain vector<HartPipe> would relocate objects in memory if resized, breaking the internal references. 
        // unique_ptr pins each HartPipe at a fixed address.
        vector<unique_ptr<HartPipe>> pipes;
        for (uint32_t i = 0; i < config.harts; i++) {
            pipes.push_back(make_unique<HartPipe>(config, i, memory, memsys, machine, header.e_entry));
        }

        atomic<bool> stageFailed{false};
        mutex errMutex;
        string errMsg;

        // set up the clock barrier.
        // std::barrier forces all (num_harts * 5) threads to wait at each phase boundary so every stage stays in lockstep/sync.
        // like a finish line that all threads try to reach and they stop there and wait before continuing.
        barrier<> clock(static_cast<ptrdiff_t>(pipes.size() * 5));

        // launch all num_harts * 5 stage threads and wait for them to finish.
        vector<thread> threads;
        Role roles[5] = {Fetch, Decode, Execute, Mem, Wb};
        // step through each hart
        for (uint32_t id = 0; id < pipes.size(); id++) {
            // for each hart there are 5 worker threads each to work on its own respective instruction stage.
            for (int j = 0; j < 5; j++) {
                // need ref() so we can do pass by reference across threads 
                // rols[j] makes it so that each worker thread start at their own instruction stage.
                threads.emplace_back(runStageThread, ref(pipes), id, roles[j], ref(machine), ref(clock), ref(stageFailed), ref(errMutex), ref(errMsg));
            }
        }
        for (auto& t : threads) {
            t.join();
        }

        // flush any remaining buffered output and return the program's exit code.
        machine.flush();
        if (stageFailed.load()) {
            cerr << "Error: " << errMsg << endl;
        }
        return machine.exitCode();

    } catch (const std::exception& e) {
        cerr << "Error: " << e.what() << endl;
        return 1;
    }
}