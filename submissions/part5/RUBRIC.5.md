# RUBRIC.5.md — Part V: Executing

## Files referenced in this write-up

* execute/execute.hpp
* execute/execute.cpp
* decode/decode.hpp
* decode/decode.cpp (Part IV file, changed so execute never has to look at the instruction word: ctrl, rs1, rs2, and funct3 are stored on the latch, load-use stall detection, and the MEM/WB bypass)
* fetch/fetch.hpp
* fetch/fetch.cpp (Part III file, changed to record the predicted next PC and to take stall and redirect inputs)
* pipeline/pipeline.hpp (the Instruction struct gained predictedPC, ctrl, rs1, rs2, and funct3, and the CTRL_* flag constants)
* pipeline/hazard.hpp (helpers shared by decode and execute)
* branchpredictor/branchpredictor.hpp, branchpredictor/branchpredictor.cpp (Part III files, unchanged, cited because execute updates the predictor)
* registers/registers.hpp (unchanged, cited because execute takes a Hart reference)
* main.cpp (driver code executing setup and pipeline clock loops for Parts I–V)
* makefile (execute/execute.cpp added to SRCS)

Line numbers below refer to the files as submitted.

main.cpp drives the pipeline execution for Part V. Because full memory and writeback stages do not exist until later parts, main.cpp manages mock downstream pipeline latches to simulate Writeback register commits, allowing the Execute stage, forwarding, load-use stalling, and branch redirection logic to run completely.

---

## Score Summary

| Category                                  | Max      | Self-Assessed |
| ----------------------------------------- | -------- | ------------- |
| A — Build and Structure                   | 0.5      | 0.5           |
| B — Core ALU Operations                   | 5.0      | 5.0           |
| C — NZCV Flags & Comparison/Branch Conds  | 4.0      | 4.0           |
| D — Load/Store Address Calculation        | 3.0      | 3.0           |
| E — Operand Forwarding                    | 3.5      | 3.5           |
| F — Stalling & the Load-Use Hazard        | 2.0      | 2.0           |
| G — Branch Resolution in Execute          | 2.0      | 2.0           |
| **Total**                                 | **20.0** | **20.0**      |

---

## How the execute stage is organized

execute.cpp has three parts. alu() (execute.cpp:6-175) is a pure function: it takes an AluOp and two operands and returns the result and the NZCV flags. evaluateBranch() (execute.cpp:178-213) turns those flags into a taken or not-taken answer for the six branches. ExecuteStage (execute.cpp:217-385) is the pipeline stage around them. Its rising_edge() (execute.cpp:246-372) goes in order: forward the operands, run the ALU, and then resolve branches and jumps against the prediction. Its falling_edge() (execute.cpp:374-381) applies the scheduled predictor update and latches next into current. To handle stalls, it is split between decode (detecting it), fetch (freezing), and the driver (connecting the two).

This is the two-phase pattern from the earlier parts. rising_edge() only reads latches (so this includes the input latch, execute's own output latch, and the MEM/WB latch) and writes only the private next register. current = next happens on the falling edge.

Everything execute needs was put on the latch by decode: aluop, memop, ctrl, rs1, rs2, funct3, and the operands.

---

## Category A — Build and Structure (0.5 pts)

**Justification:** The execute stage is in its own files, execute/execute.hpp and execute/execute.cpp. The makefile lists execute/execute.cpp in SRCS (makefile:12). The project builds with g++ -std=c++23 -Wall -Wextra with no warnings and no errors, and uses only the C++ standard library, so there are no external dependencies. All integers are fixed-width types (uint32_t, int32_t, uint64_t, int64_t, uint8_t), and every place a wider value is stored into a narrower one has an explicit cast. Shift amounts are always masked to 5 bits before shifting (execute.cpp:149, 153, 157), so there are no undefined shifts. I asked Sir Daniel if signed values are allowed to which he said yes, so signed values are only produced by explicit static_cast<int32_t> and the unsigned operands are never mixed with signed ones without a cast, so there are no signedness warnings.

alu() and evaluateBranch() are declared in execute.hpp (execute.hpp:24-25) as pure functions so they can be evaluated independently from the pipeline stage.

---

## Category B — Core ALU Operations (5.0 pts)

**Justification:** alu() (execute.cpp:6-175) is one switch on the AluOp it is given, and it has one case for each of the thirteen operations. It only reads its three arguments, so the ALU does not know anything about the instruction. rising_edge() calls it with the left and right operands that decode filled in (after forwarding) and the aluop from the latch (execute.cpp:280-283).

* **Add and Sub** (execute.cpp:14-47 and 49-74): 32-bit results from a 64-bit addition (Category C covers the flags).
* **Mul** (execute.cpp:77-79): the low 32 bits of the product. MULH, MULHSU, and MULHU share the Mul operation and are finished in rising_edge() using funct3 (execute.cpp:301-331), with 64-bit signed times signed, signed times unsigned, and unsigned times unsigned products shifted right by 32.
* **Div and Rem** (execute.cpp:84-103 and 120-134): cast to int32_t so the division is signed, with truncation toward zero. Division by zero returns all ones for Div (-1) and the dividend for Rem. INT_MIN / -1 returns INT_MIN, and INT_MIN % -1 returns 0. These are the results the RISC-V manual defines, and they also avoid the host's undefined behavior for those two cases.
* **DivU and RemU** (execute.cpp:105-116 and 136-144): unsigned, with all ones for division by zero and the dividend for the remainder.
* **LeftShift, RightShiftA, and RightShiftL** (execute.cpp:146-158): the amount is right & 0x1F. RightShiftA casts the left operand to int32_t so the shift copies the sign bit, and RightShiftL leaves it unsigned.
* **Or, Xor, and And** (execute.cpp:160-170).
* **SLT and SLTU** (execute.cpp:288-299): see Category C.

The default case returns zero (execute.cpp:172-173). 

---

## Category C — NZCV Flags and Comparison/Branch Conditions (4.0 pts)

**Justification:** All four flags come from one wide addition, as the write-up describes. Add computes (uint64_t)a + (uint64_t)b (execute.cpp:17), and Sub computes (uint64_t)a + (uint64_t)(~b) + 1 (execute.cpp:51). In both, r is the low 32 bits of the wide sum, and the flags are read from that:

* **N** is the sign bit of r (execute.cpp:24-26 and 56-58).
* **Z** is r == 0 (execute.cpp:30-32 and 60-62).
* **C** is bit 32 of the wide sum (execute.cpp:36-38 and 65-67). For Sub this means C == 1 when there was no borrow, so a >= b unsigned. I chose this convention once and use it everywhere.
* **V** is ((~(a ^ b) & (a ^ r)) >> 31) & 1 for Add (execute.cpp:42-44) and (((a ^ b) & (a ^ r)) >> 31) & 1 for Sub (execute.cpp:70-72).

**SLT and SLTU** (execute.cpp:288-299): there is no AluOp for them, so decode gives them Sub, and execute uses funct3 to place the condition in bit 0 of the result. SLT/SLTI (funct3 = 2) is N != V ? 1 : 0, and SLTU/SLTIU (funct3 = 3) is C == 0 ? 1 : 0. Branches also use Sub, but their funct3 is never 2 or 3 (decode treats those branch encodings as illegal), so the two uses of Sub cannot collide.

**Branch conditions** (evaluateBranch, execute.cpp:178-213) use only the flags from the Sub, with no second comparison: BEQ is Z, BNE is !Z, BLT is N != V, BGE is N == V, BLTU is !C, and BGEU is C. rising_edge() calls it with the flags from the same alu() call (execute.cpp:342).

---

## Category D — Load/Store Address Calculation (3.0 pts)

**Justification:** The ALU does not decide that a load or store is an addition. Decode does, in decodeOp(), where LOAD (decode.cpp:269-291) and STORE (decode.cpp:293-311) leave the operation as the default Add and set only memop. Decode also sets the operands: left is the base register value and right is the offset, sign-extended with signExtend() (decode.cpp:69 for I-type and decode.cpp:80 for S-type, via extract()). Execute then simply runs alu() on the aluop it was given (execute.cpp:280-283), so the address lands in next.result for the memory stage. This is the only place the address is calculated, and execute has no load or store special case in its ALU path.

For a store, the value to be stored is in disp (the strval field), put there by decode (decode.cpp, S-type case). The ALU never touches it. The only thing execute does with a store is forward that value if it depends on an earlier instruction (execute.cpp:266-270). To know that rs2 is store data and not an ALU operand, it uses isStoreMemop(input.memop) (pipeline/hazard.hpp:65-67), which tests bit 2 of the memop that decode set. So it relies on what decode decided, and it does not read the opcode.

---

## Category E — Operand Forwarding (3.5 pts)

**Justification:** forward() (execute.cpp:220-244) takes a register number and the value decode read from the register file, and returns the newest value in the pipeline for that register, or the register file value if none is found. It checks, in this order:

1. If the register is x0, it returns the register file value (execute.cpp:229-231). x0 is never forwarded, so a bubble or any instruction with rd = 0 can never create a spurious match.
2. The EX/MEM latch, which is execute's own output latch current (execute.cpp:236-238). Because it is checked first, the nearer producer wins when two in-flight instructions write the same register.
3. The MEM/WB latch, which execute gets as a const reference (execute.hpp:34 and execute.cpp:240-242).

A producer that does not write a register (a store or a branch) has rd = 0, so it can never match a register number that is not 0.

rising_edge() decides which operands to forward from fields that decode set, not from the opcode. If ctrl has CTRL_USES_RS1, left is forwarded using rs1 (execute.cpp:263-265). If ctrl has CTRL_USES_RS2, rs2 is forwarded into right, or into disp if the instruction is a store (execute.cpp:266-272). Decode's usesRs1() and usesRs2() (pipeline/hazard.hpp:17-53) set those flags only for instructions that really read the register, so instructions like LUI or JAL, whose register-looking bits are immediate data, are never forwarded into.

Execute only ever reads current (the EX/MEM latch) and the MEM/WB latch. It never reads next or any other stage's next buffer, so it only reads values that are stable on the rising edge.

One more hazard is outside execute. When the producer is in writeback while the consumer is in decode (three instructions apart), the register file has not been written yet, and execute is too late to fix it. Decode handles that case by bypassing from the MEM/WB latch in readReg() (decode.cpp:368-373, with the pointer set through setWriteback(), decode.hpp:57).

---

## Category F — Stalling and the Load-Use Hazard (2.0 pts)

**Justification:** Forwarding cannot fix a load followed immediately by an instruction that uses it, because the loaded value does not exist until the memory stage. The stall is split across three places.

* **Detection and bubble in decode.** In rising_edge(), decode checks whether the instruction currently in execute (its own current latch, the ID/EX register) is a load with rd != 0 and whether its rd matches rs1 or rs2 of the instruction being decoded, using usesRs1() and usesRs2() so that only real source registers count (decode.cpp:424-433). If so, it emits one bubble instead of the instruction and sets stallThisCycle, which is exposed through stalled() (decode.cpp:556-558). Store data counts too, since rs2 of a store is a source.
* **Freezing the front end in fetch.** falling_edge() takes a stall input. On a stall it returns before updating the PC or the IF/ID latch (fetch.cpp:163-166), so the same instruction is still waiting and decode reads it again next cycle. Instret is not counted for a stall cycle, because the instruction will be fetched again.
* **The connection in main.cpp.** main.cpp reads decode.stalled() between the rising and falling edges and passes it to fetch.falling_edge()..

Exactly one cycle is lost. The cycle after the stall, decode's current latch holds the bubble, so the check does not fire again, and the consumer moves on. By the time the consumer reaches execute, the load is in the MEM/WB latch, and forward() takes the loaded value from there (execute.cpp:240-242). The memory stage has to put the loaded value in result for this to work.

---

## Category G — Branch Resolution in Execute (2.0 pts)

**Justification:** Branches and jumps are resolved in rising_edge() (execute.cpp:333-371), after the ALU has run. Decode tagged them with CTRL_BRANCH, CTRL_JAL, and CTRL_JALR (decode.cpp:413-422), so execute does not check opcodes (execute.cpp:335-337). The steps are:

1. **Real direction.** A conditional branch calls evaluateBranch() on the flags of the Sub that the ALU just did, using the forwarded operands, so the condition never uses stale register values. JAL and JALR are always taken (execute.cpp:342).
2. **Real target.** Branches and JAL use pc + disp. For JALR, the ALU has already computed rs1 + imm from the forwarded rs1, and bit 0 is cleared with & ~1u (execute.cpp:347). The real next PC is the target if taken and pc + 4 if not (execute.cpp:348).
3. **Link value.** For JAL and JALR, the ALU result is replaced with pc + 4, so rd gets the return address (execute.cpp:351-353).
4. **Predictor update.** For a conditional branch, the real outcome is scheduled (execute.cpp:358-362) and applied on the falling edge (execute.cpp:374-379). Fetch reads the predictor on the rising edge, so it never sees the table change in the middle of a phase. The predictor is the existing shift register, which shifts the new outcome into the 2-bit history, so nothing in the predictor had to change.
5. **Comparison with the prediction.** The real next PC is compared with predictedPC, which fetch put on the instruction (fetch.cpp:119-130). If they differ, execute sets redirecting() and redirectTarget() (execute.cpp:367-370). This one comparison covers branches, JAL, and JALR, so none of them bypasses it. When they match, nothing is raised and there is no bubble.

**Squash and redirect.** main.cpp reads redirecting() between the rising and falling edge and does three things (main.cpp:139–146). decode.falling_edge(true) turns the ID/EX latch into a bubble (decode.cpp:536-541). fetch.falling_edge(..., redirect, target) turns the IF/ID latch into a bubble and loads the PC with the corrected target (fetch.cpp:140-161). That squashes both wrong-path instructions, the one in decode and the one in fetch. Decode's squash path returns before the illegal-instruction park, so a squashed instruction can never park the HART.

Two details are covered. The wrong-path instruction that fetch fetched in the redirect cycle still counts toward instret (fetch.cpp:143-145), since flushed instructions count. And if the wrong path ran off the end of RAM, the fetch fault that parked the HART is undone by the redirect (fetch.cpp:147-154), because any fetch fault that happens while a branch is still in flight was on the wrong path. Illegal-instruction parks are never undone. JALR always redirects, because fetch cannot know a register-dependent target and predicts pc + 4. JAL is predicted taken by fetch, so a correct JAL costs no bubble.