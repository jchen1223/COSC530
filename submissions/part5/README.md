# README.5.md

## File locations
In this document, /project means the directory that holds main.cpp and the makefile.

| File                       | Location                                      |
| -------------------------- | --------------------------------------------- |
| main.cpp                   | /project/main.cpp                             |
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
- **pipeline/pipeline.hpp** The Instruction struct now carries the extra fields the execute stage needs: predictedPC (where fetch sent the PC after this instruction), ctrl (flag bits set by decode: CTRL_USES_RS1, CTRL_USES_RS2, CTRL_BRANCH, CTRL_JAL, CTRL_JALR), and rs1, rs2, and funct3 (decoded once in decode). These exist so that the execute stage never has to look at the raw instruction word. The write-up's original fields are unchanged.
- **pipeline/hazard.hpp** holds the small helpers shared by decode and execute: getrs1RegisterFromOffset(), getrs2RegisterFromOffset(), usesRs1(), usesRs2(), isLoadMemop(), and the new isStoreMemop(). I also corrected the comment on isLoadMemop(), which listed the wrong memop values (the real ones are 0b001/010/011 for loads and 0b101/110/111 for stores).
- **decode/decode.cpp and decode.hpp**
  - rising_edge() now stores ctrl, rs1, rs2, and funct3 on the instruction it passes to execute.
  - It detects the load-use hazard and raises a stall flag (DecodeStage::stalled()), emitting one bubble.
  - DecodeStage::setWriteback() points decode at the MEM/WB latch so a value that writeback has not yet written to the register file can be bypassed into the operand read.
  - falling_edge(squash) turns the ID/EX latch into a bubble when execute reports a misprediction.
  - **Correction to README.4:** MULH, MULHSU, and MULHU now decode as legal instructions with the Mul operation, and execute tells the four multiply instructions apart by funct3. README.4 said they were illegal.
- **fetch/fetch.cpp and fetch.hpp**
  - rising_edge() records where fetch sent the PC (predictedPC): JAL is always predicted taken, a conditional branch asks the branch predictor, and everything else (including JALR) falls through to pc + 4.
  - falling_edge() takes stall and redirect inputs. A stall freezes the PC and the IF/ID latch. A redirect emits a bubble and loads the corrected PC.
  - On a redirect, the wrong-path instruction fetched that cycle still counts toward instret, and a fetch fault that happened on the wrong path is undone (explained in Notes).
  - I also replaced two stale TODO comments in fetch.hpp.
- **makefile** now also compiles execute/execute.cpp.
- **main.cpp** is updated to incorporate Part V execution. It runs through Parts I–IV setup and tests the combined Fetch, Decode, and Execute pipeline stages in a unified two-phase clock loop.
- The memory, ELF loader, configuration, register, and branch predictor files are unchanged.

## Requirements
- g++ with C++23 support

## Build
From the project root (the directory that holds main.cpp and the makefile):

    make

Or compile manually with:

    g++ -std=c++23 -Wall -Wextra main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp elf/elf_loader.cpp fetch/fetch.cpp branchpredictor/branchpredictor.cpp decode/decode.cpp execute/execute.cpp -o vm

This produces an executable named `vm`. 

## Run
    ./vm -i path/to/stdio.elf

This runs the Part III and Part IV demos exactly as before. I will probably remove them in the final version. It's just sad to get rid of work.

To see the execute stage work, run the Part V test driver:

    make test

This runs the driver in main.cpp, executing Parts I through V sequentially:
1. Parses configuration and loads the specified ELF binary into memory.
2. Demonstrates the Fetch stage in isolation (Part III).
3. Demonstrates combined Fetch and Decode stage execution (Part IV).
4. Demonstrates full pipeline execution across Fetch, Decode, and Execute stages (Part V).

Because the memory and writeback stages do not exist yet in the full hardware implementation, main.cpp maintains mock pipeline latches for MEM/WB and handles register commits to demonstrate execution, operand forwarding, stalling, and branch redirection cycles.

1. **ALU unit tests** call alu() and evaluateBranch() directly: every AluOp, divide by zero, INT_MIN / -1, shift amounts that need masking, the NZCV flags, and all six branch conditions checked against plain C++ comparisons for every pair of eight boundary values (0, 1, 2, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFE, 0xFFFFFFFF).
2. **Pipeline tests** run small RISC-V programs through the real fetch, decode, and execute stages. The programs are built by tiny encoder functions in the test file, so no RISC-V toolchain is needed. They cover forwarding at distance 1, 2, and 3, the nearer producer winning, x0 never being forwarded, SLT/SLTU/MUL*, load-use stalls (including a store whose data comes from the load), taken and not-taken branches, the predictor learning a loop, all six branch conditions across the signed/unsigned boundary, JAL, JALR, and a wrong-path fetch fault.

Because the memory and writeback stages do not exist yet, the test file contains a small stand-in for them (the MEM/WB latch, loads, stores, and the register write). It is only in the test file and is not part of the machine. The cycle order in Pipe::cycle() (tests/part5_test.cpp) is the order the real driver should use: all rising edges, then all falling edges, with the stall and redirect signals passed to fetch and decode.

## Clean
    make clean

This removes the object files, dependency files, and the vm executable. 

## Notes
These are design decisions where the write-up leaves a gap. Each one is deliberate.
- **Execute never reads the instruction word.** Everything it needs comes from fields that decode fills in: ctrl, rs1, rs2, funct3, memop, aluop, and the operands. The ALU function itself dispatches only on aluop.
- **SLT, SLTU, and MULH/MULHSU/MULHU:** The AluOp enum cannot be extended, so decode gives SLT, SLTI, SLTU, and SLTIU the Sub operation and the four multiplies the Mul operation. Execute uses funct3 to turn the subtraction into a 0 or 1, and to pick the high or low half of the product. A branch also uses Sub, but its funct3 is never 2 or 3 (those branch encodings are illegal), so there is no collision.
- **Flags:** N, Z, C, and V all come from one 64-bit addition. Subtraction is a + ~b + 1. C == 1 means no borrow (a >= b unsigned), and that convention is used everywhere (BLTU, BGEU, SLTU).
- **Divide:** Division by zero returns all ones (and the dividend for remainder). INT_MIN / -1 returns INT_MIN, and INT_MIN % -1 returns 0, as the RISC-V manual specifies.
- **Loads and stores:** The ALU adds the base and the offset, and the address goes into result. The value a store writes stays in disp (strval) and is not touched by the ALU. Execute uses the memop that decode set to know that rs2 is the store data and not an ALU operand.
- **Forwarding:** Execute forwards from the EX/MEM latch (its own output) and the MEM/WB latch, both read on the rising edge. The nearer producer wins, and x0 is never forwarded. A producer that does not write a register has rd = 0, so it can never match. A value in EX/MEM is only valid to forward if it is not a load, because a load's result is still the address at that point. The load-use stall guarantees that case never arises.
- **Three-instruction distance:** When the producer is in writeback while the consumer is in decode, the register file has not been written yet. Decode bypasses the value from the MEM/WB latch for that case.
- **Load-use stall:** Decode sees that the instruction in execute is a load whose rd matches one of its own sources. It emits one bubble and raises stalled(). main.cpp passes that to fetch, which freezes the PC and the IF/ID latch, so the same instruction is decoded again next cycle. After the one-cycle stall the load is in MEM/WB, and execute forwards its value from there. The memory stage will have to put the loaded value in result for that to work.
- **Branches and jumps:** Execute computes the real direction (the NZCV flags for branches, always taken for JAL and JALR) and the real target (pc + disp, or rs1 + imm with bit 0 cleared for JALR). It compares the resulting next PC with predictedPC. On a mismatch it raises redirecting() and redirectTarget(), and the driver in main.cpp squashes IF and ID and loads the PC. A correct prediction costs no bubble. This single comparison covers branches, JAL, and JALR.
- **JALR is never predicted:** Fetch cannot know the target (it depends on a register), so it falls through to pc + 4 and execute always redirects. JAL is always predicted taken by fetch, so it only redirects if something is wrong.
- **Link value:** For JAL and JALR, execute replaces the ALU result with pc + 4, so rd receives the return address. Decode still does not compute it.
- **Predictor update:** Only conditional branches update the predictor. The update is scheduled on the rising edge and applied on the falling edge, so fetch (which reads the predictor on the rising edge) never sees it change in the middle of a phase.
- **Wrong-path fetch faults:** A fetch fault parks the HART on the falling edge. If a branch is still in flight when that happens, the faulting fetch was on the wrong path. When the redirect arrives, fetch undoes a park caused by an instruction access fault or instruction page fault, so the corrected path can run. Illegal-instruction parks are never undone, and a squashed instruction never parks the HART.
- **instret:** The wrong-path instruction fetched during a redirect cycle still counts, since flushed instructions count. An instruction fetched during a stall cycle does not count, because it is fetched again.
- **Not done in execute yet:** CSR instructions, ECALL, SFENCE.VMA, and the atomics pass through execute with their operands and an Add. The ALU does not do anything special for them, since they are completed in the memory and writeback parts.
- **Memory and writeback do not exist yet.** The register file starts at all zeros and mock latches in main.cpp demonstrate multi-stage pipe flow.