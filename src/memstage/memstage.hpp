#ifndef MEMSTAGE_HPP
#define MEMSTAGE_HPP

#include <cstdint>
#include "../pipeline/pipeline.hpp"
#include "../registers/registers.hpp"
#include "memsys.hpp"
#include "mmu.hpp"

/*
 * for multi cycle memory, every cache level that misses adds one cycle. While the access is "in flight" the
 * stage reports stalled() == true. The driver freezes fetch, decode and execute, the EX/MEM latch is held,
 * so that the same instruction is presented again next tick and MEM/WB receives a bubble. The instruction
 * finishes after the last stall cycle with the data it already fetched, so nothing is dropped or repeated.
 *
 * for faults, the instruction needs to NOT touch memory or a register and the MEM/WB latch
 * gets a bubble, then the HART parks on the falling edge, and then faulted() tells the driver to squash the
 * younger instructions still in IF/ID/EX.
 */

class MemStage {
    private:
        Hart& hart;
        
        // MemSystem will be shared across all harts. All harts has to go through it.
        MemSystem& sys;

        // though all harts have their own mmu and tlb because they have their own satp register.
        // though they share the l3 cache and ram but all harts have their own l1 and l2 caches.
        Mmu& mmu;
        uint32_t hartId;

        Instruction current;   // MEM/WB latch (read by writeback and by forwarding)
        Instruction next;      // written on the rising edge

        // fault book keeping stuff
        bool faultThisCycle = false;
        ParkReason faultReason = ParkReason::None;

        // multi-cycle access bookkeeping
        bool stallThisCycle = false;
        // this is true when an access already happened and we are waiting out its latency
        bool busy = false;          
        // stall cycles still to wait
        uint32_t stallLeft = 0;     
        // the completed instruction, released when the wait is over
        Instruction finished;       

        // records the fault for this cycle and turns the instruction into a bubble.
        void fault(const Instruction& input, ParkReason reason);
        // called once the access is done. If it missed anywhere, starts the stall.
        void finishAccess(uint32_t misses);

    public:
        MemStage(Hart& h, MemSystem& s, Mmu& m);

        // translate the virtual address to physical address, does the bounds/alignment check, 
        // then perform the access through the MemSystem. 
        void rising_edge(const Instruction& input);
        // falling_edge: latch next to current which is the MEM/WB latch or publishes a bubble
        void falling_edge();
        const Instruction& output() const;

        // if the function returns true then
        // freeze fetch/decode/execute this tick and the MEM/WB latch gets a bubble.
        bool stalled() const { return stallThisCycle; }

        // if the function detects that an instruction faulted this tick, 
        // then the driver squashes IF/ID/EX.
        bool faulted() const { return faultThisCycle; }

        // returns the program counter of the faulting instruction 
        // so that the driver can leave the program counter pointing at it.
        uint32_t faultPC() const { return next.pc; }
};

#endif