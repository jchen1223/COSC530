# RUBRIC.4.md — Part IV: Decoding

## Files referenced in this write-up

* decode/decode.hpp
* decode/decode.cpp
* pipeline/pipeline.hpp (updated for Part IV with the AluOp enum and the pc field)
* fetch/fetch.cpp (Part III file, one line added so fetch records each instruction's own pc)
* main.cpp (Part IV demo section)
* makefile (decode/decode.cpp added to SRCS)
* sign_extend.hpp (Part I file, unchanged, used by every immediate)
* registers/registers.hpp, registers/registers.cpp (Part I and III files, unchanged, cited because decode reads the register file through Registers::read() and parks the HART through Hart::park())
* config/config.hpp (Part I file, unchanged, cited because decode reads Config::m and Config::a)

Line numbers below refer to the files as submitted.

I also wrote unit tests for each category while developing. They are not part of the submission, but I mention what they checked, since it is how I verified each category.

---

## Score Summary

| Category                                  | Max      | Self-Assessed |
| ----------------------------------------- | -------- | ------------- |
| A — Build and Structure                   | 0.5      | 0.5           |
| B — Opcode Decode & Type Classification   | 1.5      | 1.5           |
| C — Field Extraction & Immediates         | 2.5      | 2.5           |
| D — Operand Selection & Reg Reads         | 2.5      | 2.5           |
| E — ALU Operation Decode                  | 1.5      | 1.5           |
| F — Special-Case & PC-Relative Setup      | 1.5      | 1.5           |
| **Total**                                 | **10.0** | **10.0**      |

---

## How rising_edge() is organized

DecodeStage::rising_edge() (decode.cpp:358-478) is one instruction passing through four steps, and each step is a rubric category: classify() (Category B), extract() (Category C), decodeOp() (Category E), and then the operand switch (Category D). Category F is the special cases inside those steps: LUI, AUIPC, JAL, and JALR. falling_edge() (decode.cpp:480-487) only latches the result. This is the two-phase pattern from Parts I and III. All the computing goes into the private next register on the rising edge, and current = next happens on the falling edge, so the execute stage will only ever see current.

---

## Category A — Build and Structure (0.5 pts)

**Justification:** The decode stage is in its own files, decode/decode.hpp and decode/decode.cpp, separate from the fetch and Part I files. The makefile lists decode/decode.cpp in SRCS (makefile:11), and main.cpp includes decode/decode.hpp (main.cpp:19) and builds a DecodeStage in the Part IV section (main.cpp:113). The project builds with g++ -std=c++23 -Wall -Wextra and uses only the C++ standard library, so there are no external dependencies. decode.cpp compiles with no warnings under those flags. I kept every integer a fixed-width type (uint32_t and uint8_t) and cast explicitly where a wider value is stored into a uint8_t (for example static_cast<uint8_t>(f.rd) at decode.cpp:401), so there are no truncation or signedness warnings.

classify(), extract(), and the Fields struct are declared in decode.hpp (decode.hpp:22, 25-30, 32) so they can be called outside the DecodeStage class, which let me unit test each one separately. decodeOp() (decode.cpp:123) is only used inside decode.cpp.

---

## Category B — Opcode Decode and Type Classification (1.5 pts)

**Justification:** classify() (decode.cpp:9-34) is a single switch on inst & 0x7F, the 7-bit opcode in inst[6:0] (decode.cpp:13). It returns one value of the InstType enum (decode.hpp:10-18: R, I, S, B, U, J, Illegal) and nothing else is used to pick the type, so funct3 and funct7 are never consulted here. The mapping follows the write-up's opcode table:

* R: OP (0x33) and AMO (0x2F), decode.cpp:14-16
* I: LOAD (0x03), OP-IMM (0x13), JALR (0x67), and SYSTEM (0x73), decode.cpp:17-21
* S: STORE (0x23), decode.cpp:22-23
* B: BRANCH (0x63), decode.cpp:24-25
* U: AUIPC (0x17) and LUI (0x37), decode.cpp:26-28
* J: JAL (0x6F), decode.cpp:29-30

Each opcode appears in exactly one case, so no opcode resolves to more than one type. JALR is I-type and JAL is J-type, which matters because their opcodes sit next to each other in the table. Any other opcode hits the default case and returns InstType::Illegal (decode.cpp:31-32). In rising_edge() (decode.cpp:364-371), an Illegal result replaces the instruction with a NOP bubble (next = Instruction{}) and sets illegalThisCycle. falling_edge() (decode.cpp:482-484) then calls hart.park(ParkReason::IllegalInstruction), so the HART parks on the falling edge like the fetch stage does and the reason is available for the hart_status system call later.

The write-up's instruction list gives the AMO opcode as 11_011, but that is JAL's opcode, and its own opcode map (Table 7) puts AMO at 01_011. I used 0x2F for AMO, which is the real encoding.

---

## Category C — Field Extraction and Immediate Reconstruction (2.5 pts)

**Justification:** All field extraction is in one function, extract() (decode.cpp:37-119), which takes the instruction word and its type and returns a Fields struct (decode.hpp:25-30). It is a switch on the type, so each case pulls out only the fields that exist in that format: R at decode.cpp:42-52, I at 54-70, S at 72-81, B at 83-93, U at 95-102, and J at 104-112. Fields that do not exist in a format stay 0. The fixed positions are rd = inst[11:7], rs1 = inst[19:15], rs2 = inst[24:20], funct3 = inst[14:12], and funct7 = inst[31:25].

Every immediate is reassembled from its scattered bits and then sign-extended with my Part I signExtend() (sign_extend.hpp). The sign bit position is the top bit of each immediate, not bit 31 of the instruction:

* **I-type** (decode.cpp:69): imm[11:0] = inst[31:20], sign bit 11.
* **S-type** (decode.cpp:80): imm[11:5] = inst[31:25] and imm[4:0] = inst[11:7], joined and sign-extended from bit 11.
* **B-type** (decode.cpp:91-92): imm[12|10:5|4:1|11] comes from inst[31], inst[30:25], inst[11:8], and inst[7]. Bit 0 is implicitly 0, so inst[11:8] is shifted left by 1. Sign bit 12.
* **U-type** (decode.cpp:101): imm[31:12] = inst[31:12], which is inst & 0xFFFFF000. It already sits in the upper 20 bits with the low 12 bits clear and fills all 32 bits, so there is nothing to sign-extend.
* **J-type** (decode.cpp:110-111): imm[20|10:1|11|19:12] comes from inst[31], inst[30:21], inst[20], and inst[19:12], with bit 0 implicitly 0. Sign bit 20.

For SLLI, SRLI, and SRAI, the shift amount is masked to 5 bits, shamt = (inst >> 20) & 0x1F (decode.cpp:67). This matters for SRAI, because its immediate field is 0x400 | shamt, and without the mask the shift amount would be wrong. funct7 is also extracted for I-type (decode.cpp:65) because the upper 7 bits of the immediate field are what tell SRAI from SRLI, as explained in the comment at decode.cpp:63-64.

And can't forget that signExtend() contains no loops or conditionals, as Part I required a long time ago.

---

## Category D — Operand Selection and Register-File Reads (2.5 pts)

**Justification:** The operand switch in rising_edge() (decode.cpp:403-475) fills the left, right, and disp fields of the pipeline Instruction struct and sets rd (decode.cpp:401). All register reads go through hart.registers.read(), and they happen inside rising_edge(), so the register file is read on the rising edge, which is when Decode is supposed to read it. The values are copied into next and only become visible to execute when falling_edge() latches them. Writeback (a later part) will write on the falling edge, so the two never race. My test for this changed a register between the two edges and checked that the decoded left operand still held the value read on the rising edge.

The operand selection by type:

* **R-type** (decode.cpp:406-409): left = rs1's value, right = rs2's value.
* **I-type** (decode.cpp:411-440): left = rs1's value and right = the sign-extended immediate (decode.cpp:434-439), which covers OP-IMM, LOAD, JALR, and ECALL. Two cases are different. For SLLI, SRLI, and SRAI, right = shamt (decode.cpp:429-433) instead of the full immediate. I should also mention that to handle the SLLI, SRLI, and SRAI I decided to store the upper bits of the immediate into the funct7 field, since those upper bits allign with where the funct7 bits are and the lower bits of the immediate would be where shamt is. For SYSTEM instructions, CSR operations (funct3 not 0) put the unsigned 12-bit CSR number in right, taken straight from inst >> 20 so it is not sign-extended (0xC00 would otherwise become 0xFFFFFC00). left is rs1's value for csrrw, csrrs, and csrrc, or the 5-bit rs1 field itself as the zimm for csrrwi, csrrsi, and csrrci (decode.cpp:417-428). This follows the RISC-V manual provided by Dr. Marz, which puts the CSR number in inst[31:20] and the 5-bit zero-extended immediate of the immediate forms in the rs1 field. The manual's rules for x0 (csrrw with rd = x0 doesn't read the CSR, and csrrs/csrrc with rs1 = x0 don't write it) depend on the register numbers and not the values, so the later stage that executes CSR instructions will read them from inst and rd. SFENCE.VMA reads both rs1 and rs2 as register values (decode.cpp:412-416).
* **S-type** (decode.cpp:442-449): left = rs1's value (the base address), right = the sign-extended offset, and disp = rs2's value, which is the value to store, as the write-up requires. rd is 0.
* **B-type** (decode.cpp:451-456): left and right are the rs1 and rs2 values, and disp holds the branch offset. rd is 0.
* **U-type** (decode.cpp:458-466) and **J-type** (decode.cpp:468-471) are covered in Category F.

rd comes from extract(), which leaves it 0 for S and B (decode.cpp:401), so rd is 0 for the types that don't write a register. I use the Fields struct as scratch space that exists only during rising_edge(). It holds the register numbers, funct fields, and raw immediate that the operand step turns into values, and the Instruction struct stays exactly the pipeline register the write-up defines (plus the pc field described in the README).

---

## Category E — ALU Operation Decode (1.5 pts)

**Justification:** decodeOp() (decode.cpp:123-356) maps opcode, funct3, and funct7 to an AluOp and a memop, and returns false if the instruction is illegal. rising_edge() calls it before reading any registers (decode.cpp:377-385). If it returns false, the instruction becomes a bubble and the HART parks, the same as an unknown opcode. If true, the result is stored as static_cast<uint8_t>(op) (decode.cpp:396) since the write-up's aluop field is a single byte.

The opcode picks the category, funct3 picks the operation within it, and funct7 settles the collisions:

* **OP** (decode.cpp:139-210): funct7 = 0x00 gives ADD, SLL, SLT, SLTU, XOR, SRL, OR, and AND (decode.cpp:166-197). funct7 = 0x20 gives only SUB (funct3 = 0) and SRA (funct3 = 5) (decode.cpp:198-209), so ADD/SUB and SRL/SRA are told apart by funct7. funct7 = 0x01 is the M extension: MUL, DIV, DIVU, REM, and REMU (decode.cpp:140-165). Any other funct7 is illegal.
* **OP-IMM** (decode.cpp:216-257): there is no funct7 for most of them, but funct7 is used for the shifts (the comment at decode.cpp:214-215 explains why). SLLI requires funct7 = 0 (decode.cpp:221-226), and SRLI vs. SRAI is funct7 = 0x00 vs. 0x20 (decode.cpp:238-249).
* **LOAD and STORE** (decode.cpp:262-281 and 286-301): forced to Add since the ALU computes the address, rs1 + offset. memop carries the direction and size: 0b0XX for loads and 0b1XX for stores, with XX = 01 for byte, 10 for halfword, and 11 for word.
* **BRANCH** (decode.cpp:306-308): Sub. funct3 values 2 and 3 do not exist for branches and are illegal.

**The -m and -a switches.** DecodeStage stores Config::m and Config::a at construction (decode.cpp:4-5). With -m off, every funct7 = 0x01 instruction returns false (decode.cpp:143-145), so the M instructions are illegal. With -a off, all AMO instructions return false (decode.cpp:334-336). Instructions from the other extensions are unaffected, and my tests checked this in both directions.

**SYSTEM and AMO validation.** ECALL requires the entire word to be 0x00000073, since the write-up says all other fields must be checked (decode.cpp:323). EBREAK (0x00100073) is also accepted: Sir Daniel Joy said it is a valid RISC-V instruction that this assignment doesn't cover, so it is treated as a NOP. rising_edge() replaces it with a bubble that keeps only its pc (decode.cpp:387-393), so the HART doesn't park and no later stage can mistake it for an ECALL. SFENCE.VMA requires funct3 = 0, funct7 = 0x09, and rd = 0, and per Daniel Joy's instruction it is only recognized and validated, not acted on, so it does not touch the TLB (decode.cpp:326-327). The other funct3 values are the six CSR instructions, and funct3 = 4 is illegal (decode.cpp:329). For AMO, funct3 must be 2 (word), and funct5 = funct7 >> 2 (the aq and rl bits are ignored) must be one of amoadd, amoswap, amoxor, amoor, amoand, amomin, amomax, amominu, amomaxu, sc, or lr, where lr also requires rs2 = 0 (decode.cpp:333-353). Sir Daniel Joy also said that atomics are not graded in Part IV, but they have to be decoded by the final version, so they are already validated.

**Decisions for instructions the ALU table has no operation for.** The write-up says not to add any other ALU operations, so AluOp is exactly the 13 listed. SLT, SLTU, SLTI, and SLTIU have no operation of their own, but the table describes Sub as "or comparison for BRANCH", so they decode as Sub, and execute will read funct3 from inst to produce the 0 or 1. MULH, MULHSU, and MULHU cannot be expressed with only Mul, and Daniel Joy said the instructions missing from the table do not have to be implemented, so they are illegal (decode.cpp:162-163) instead of being decoded as Mul, which would silently give a wrong answer. FENCE, FENCE.TSO, and PAUSE are not required either, so their opcode (0x0F) is illegal in classify().

---

## Category F — Special-Case Instructions and PC-Relative Setup (1.5 pts)

**Justification:** These four instructions are handled in the operand switch and in decodeOp(), and I tested them directly.

* **LUI** (decode.cpp:462-465): left = 0 and right = the upper immediate, and the ALU operation is Add, so the result is the upper immediate added to 0.
* **AUIPC** (decode.cpp:460-461): left = input.pc and right = the upper immediate, so the result is the instruction's own address plus the immediate. I use the instruction's own pc and not pc + 4. Decode cannot read hart.pc for this, because fetch has already advanced it by the time the instruction reaches decode, so fetch stores each instruction's address in the new pc field of the Instruction struct (next.pc = hart.pc; at fetch.cpp:106, right after next.inst = word; at fetch.cpp:104). The Part IV demo shows it working in the real pipeline: for stdio.elf, the first instruction (auipc sp, 0xfe) decodes with left = 0x24f0, its own address.
* **JAL** (decode.cpp:468-471): J-type, with the sign-extended offset in disp and rd captured. The write-up says the ALU does nothing for J-type, so left and right stay 0 and the operation is the default Add. The offset is not added to the pc in decode. The pc travels with the instruction in Instruction::pc (pipeline.hpp:36), and the branch/jump logic will do pc + disp in a later stage. My test encoded JAL offsets across the full legal 21-bit range, including both extremes (-1048576 and +1048574) and offsets that hit each scrambled bit group, with an encoder written independently of extract().
* **JALR** (decode.cpp:434-439, and decode.cpp:311-312 for validation): I-type, as classify() already decided, so left = rs1's value and right = the sign-extended immediate, which is rs1 + imm and not PC-relative. My test decoded the same JALR at two different pcs and checked the operands did not change, and checked a negative immediate.

For both JAL and JALR, rd should receive the instruction's own pc + 4 (the return address). Decode does not compute it. Later stages can compute it from Instruction::pc, which is why the pc field is kept in the struct.