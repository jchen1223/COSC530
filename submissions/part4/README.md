# README.4.md

## File locations
In this document, /project means the directory that holds main.cpp and the makefile.

| File                       | Location                                      |
| -------------------------- | --------------------------------------------- |
| main.cpp                   | /project/main.cpp                             |
| decode.hpp / .cpp          | /project/decode/                              |
| pipeline.hpp               | /project/pipeline/pipeline.hpp                |
| fetch.hpp / .cpp           | /project/fetch/                               |
| branchpredictor.hpp / .cpp | /project/branchpredictor/                     |
| registers.hpp / .cpp       | /project/registers/                           |
| memory.hpp / .cpp          | /project/memory/                              |
| elf_loader.hpp / .cpp      | /project/elf/                                 |
| config.hpp / .cpp          | /project/config/                              |
| sign_extend.hpp            | /project/sign_extend.hpp                      |
| makefile                   | /project/makefile                             |

## Changes to earlier parts
- **pipeline/pipeline.hpp** now has the AluOp enum from the write-up so the 13 operations, and one extra field in Instruction, uint32_t pc. The write-up's Instruction struct has no place for the instruction's own address, but AUIPC needs it and branches, JAL, and JALR will need it in later parts. Therefore our very own goated TA, Daniel Joy, confirmed that the pc can be kept in the Instruction struct and set in the fetch stage. The original fields are unchanged and aluop is still a uint8_t, so decode stores static_cast<uint8_t>(AluOp::X).
- **fetch/fetch.cpp** has one added line in rising_edge(): next.pc = hart.pc;, right after next.inst = word;, so the fetched instruction carries its own address before the PC moves on. Nothing else about fetch changed.
- **main.cpp** has a new Part IV section that runs fetch and decode together for four cycles on HART 0.
- **makefile** now also compiles decode/decode.cpp.
- The memory, ELF loader, configuration, register, and branch predictor files are unchanged from Part III.

## Requirements
- g++ with C++23 support

## Build
From the project root (the directory that holds main.cpp and the makefile):

    make

Or compile manually with:

    g++ -std=c++23 -Wall -Wextra main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp elf/elf_loader.cpp fetch/fetch.cpp branchpredictor/branchpredictor.cpp decode/decode.cpp -o vm

This produces an executable named `vm`.

## Run
    ./vm -i path/to/stdio.elf

-m off and -a off make the RV32M and RV32A instructions decode as illegal instructions.

The Part IV demo runs after the Part III output. It restarts HART 0 at the entry point and runs four cycles with fetch and decode both active. Each cycle the stages run their rising edges first and their falling edges second, so decode reads the instruction fetch latched on the previous cycle. This means decode's output lags fetch by one cycle, and the first line is the default NOP bubble. Each line prints the decoded instruction word, its pc, the left, right, and disp operands, rd, aluop (the AluOp enum index, Add = 0), and memop. For stdio.elf the output is:

    Part IV: fetch + decode
    cycle 0: inst=0x13 pc=0x0 left=0x0 right=0x0 disp=0x0 rd=0 aluop=0 memop=0
    cycle 1: inst=0xfe117 pc=0x24f0 left=0x24f0 right=0xfe000 disp=0x0 rd=2 aluop=0 memop=0
    cycle 2: inst=0xb1010113 pc=0x24f4 left=0x0 right=0xfffffb10 disp=0x0 rd=2 aluop=0 memop=0
    cycle 3: inst=0x1197 pc=0x24f8 left=0x24f8 right=0x1000 disp=0x0 rd=3 aluop=0 memop=0

Cycle 1 is auipc sp, 0xfe: left is the instruction's own address (0x24f0) and right is the upper immediate. Cycle 2 is addi sp, sp, -1264: right is the sign-extended immediate. Its left operand is 0 because the register file is still empty, since nothing writes registers until the writeback stage exists in a later part. Cycle 3 is auipc gp, 1 at 0x24f8.

## Clean
    make clean

This removes the object files, dependency files, and the vm executable.

## Notes
These are design decisions where the write-up leaves a gap. Each one is deliberate.
- **Parking:** An illegal instruction is replaced with a NOP bubble on the rising edge and the HART is parked on the falling edge with ParkReason::IllegalInstruction.
- **SLT, SLTU, SLTI, SLTIU:** The ALU table has no operation for these, and the table says Sub is also used for comparison, so they decode as Sub. Execute will have to read funct3 from inst to turn the subtraction into a 0 or 1.
- **MULH, MULHSU, MULHU:** These cannot be expressed with only the Mul operation, and the TA said the instructions missing from the ALU table do not need to be implemented, so they decode as illegal instructions.
- **Branches:** They decode as Sub. Execute will read funct3 to decide the condition, and disp holds the branch offset.
- **Loads and stores:** The ALU operation is Add (the address). memop carries only direction and size (0b0XX load, 0b1XX store; XX = 01 byte, 10 halfword, 11 word). Signed vs. unsigned loads are told apart later by funct3 in inst.
- **CSR instructions:** right holds the unsigned 12-bit CSR number and left holds the rs1 register value (csrrw, csrrs, csrrc) or the 5-bit zimm (csrrwi, csrrsi, csrrci).
- **SFENCE.VMA:** It is recognized and validated (funct3 = 0, funct7 = 0x09, rd = 0) and left and right hold the rs1 and rs2 values. It does not touch the TLB yet.
- **ECALL:** It is decoded as a legal instruction. It doesn't do anything yet, since system calls are handled in the writeback stage in a later part.
- **EBREAK:** It is a valid RISC-V instruction that this assignment doesn't cover, so (per the TA) it decodes as a NOP: no HART park, and decode replaces it with a bubble that keeps only its pc.
- **FENCE, FENCE.TSO, PAUSE:** These are not required, so they currently decode as illegal instructions.
- **JAL and JALR link value:** Decode does not compute pc + 4 for rd. The instruction's own pc travels in Instruction::pc, so a later stage can compute it.
- **Atomics:** AMO instructions (opcode 0x2F) are classified, validated, and gated by -a, but the operations themselves come in a later part. Valid encodings are amoadd, amoswap, amoxor, amoor, amoand, amomin, amomax, amominu, amomaxu, lr, and sc. The memory stage will need to check the opcode in inst, since memop is 0 for these.
- The register file starts at all zeros and nothing writes it yet, so register operands read as 0 in the demo.
- I wrote unit tests for each rubric category while developing. They are not part of this submission.