# RUBRIC.3.md — Part III: Fetching

## Files referenced in this write-up

* fetch/fetch.hpp
* fetch/fetch.cpp
* branchpredictor/branchpredictor.hpp
* branchpredictor/branchpredictor.cpp
* pipeline/pipeline.hpp
* main.cpp
* registers/registers.hpp, registers/registers.cpp (Part I files, updated for Part III with the HART park state)
* memory/memory.hpp, memory/memory.cpp (Part I files, unchanged, cited because fetch reads RAM through Memory::readByte() and Memory::size())
* elf/elf_loader.cpp (Part II file, unchanged, cited because setEntryPoint() sets the starting PC)
* sign_extend.hpp (Part I file, unchanged, not used by fetch yet)

Note: the Part III rubric spells the default prediction switch -bdp. The project write-up and the configuration table spell it -bpD, and the rubric's spelling appears to be a typo. This submission uses -bpD (Config::bpD).

---

## Score Summary

| Category                              | Max      | Self-Assessed |
| ------------------------------------- | -------- | ------------- |
| A — Build and Structure               | 0.5      | 0.5           |
| B — Instruction Fetch & Endianness    | 3.0      | 3.0           |
| C — Pipeline Instruction Structure    | 2.5      | 2.5           |
| D — Branch Predictor Table            | 3.5      | 3.5           |
| E — Shift-Register Implementation     | 0.5      | 0.5           |
| **Total**                             | **10.0** | **10.0**      |

---

## Category A — Build and Structure (0.5 pts)

**Justification:** The fetch stage lives in its own files, fetch/fetch.hpp and fetch/fetch.cpp, separate from the Part I and Part II files. The branch predictor is in its own folder (branchpredictor/branchpredictor.hpp and branchpredictor/branchpredictor.cpp) because Fetch calls it now and Execute will call it later, and the pipeline intermediate-register struct is in pipeline/pipeline.hpp because every later stage will share it. main.cpp includes these at main.cpp:17-18 and uses them in the Part III section starting at main.cpp:95. The makefile compiles fetch/fetch.cpp and branchpredictor/branchpredictor.cpp as part of SRCS and uses -MMD -MP so header changes trigger the correct rebuilds. The project builds with g++ -std=c++23 -Wall -Wextra and uses only the C++ standard library, so there are no external dependencies.

Two Part I files changed for Part III. registers/registers.hpp gained a ParkReason enum (registers.hpp:37-43) and, inside Hart, a parked flag, a parkReason field, and a park() function (registers.hpp:66-69). These support parking the HART when a fetch faults, which the write-up asks for in Part III. registers/registers.cpp was not functionally changed.

---

## Category B — Instruction Fetch and Little-Endian Assembly (3.0 pts)

**Justification:** FetchStage::fetchWord() (fetch.cpp:18-45) is the memory seam for instruction fetch. It first checks SATP.MODE, which is bit 31 of the satp CSR and tells whether virtual memory is on or off. The check reads the CSR through hart.getCSRregister(0x180) (fetch.cpp:22). If the mode bit is set, it calls translate() (fetch.cpp:14-16). SV32 translation is not implemented yet, so translate() is a stub that fails and makes the fetch fault with ParkReason::InstrPageFault. With the MMU off, satp is hardwired to 0, so the physical address equals the virtual address.

The bounds check at fetch.cpp:30 verifies that all four bytes lie inside RAM before any byte is read. It is written as paddr > memory.size() || memory.size() - paddr < 4 instead of paddr + 3 >= size so that an address near 0xFFFFFFFF cannot wrap around and slip past the check. I don’t think overflow can happen with the default memory size, but it doesn’t hurt to check. Anyways, because Memory::readByte() throws on an out-of-range address, checking first turns a bad PC into a clean fault (ParkReason::InstrAccessFault) instead of an exception.

The four bytes are read at fetch.cpp:40-43 and combined with explicit shifts (byte 0 as-is, byte 1 << 8, byte 2 << 16, byte 3 << 24), so the instruction is explicitly little-endian and does not depend on the host's byte order. Each byte is cast to uint32_t before shifting to avoid truncation. I verified this against the memory dump: for stdio.elf (entry 0x24f0), xxd -s 0x24f0 -l 16 mydump.bin shows 17e1 0f00 1301 01b1 9711 0000 9381 010f, and the fetched words are 0x000fe117, 0xb1010113, 0x00001197, and 0x0f018193, which are those bytes in reverse order for each word.

The PC is handled in two phases, following the two-phase clock. In FetchStage::rising_edge() (fetch.cpp:64-120), fetch reads hart.pc but never writes it. It computes the next PC into the private member nextPC (default hart.pc at fetch.cpp:76, then hart.pc + 4 at fetch.cpp:106 on a successful fetch). In FetchStage::falling_edge() (fetch.cpp:125-140), the PC is committed with hart.pc = nextPC. Fetch starts at e_entry because setEntryPoint() (elf_loader.cpp:187-191, called at main.cpp:93) sets every HART's PC to the ELF entry point after all segments are loaded, before the first fetch.

The write-up says the PC does not always advance by 4 because branches and jumps redirect it. Sir Daniel Joy explained to me that I need to check if the instruction is a branch and the methods or functions doesn't need to be flushed out entirely. In rising_edge() (fetch.cpp:111-116), if isBranchOrJump(word) is true, fetch asks the predictor (predictor.predict(hart.pc)) and, if the prediction is taken, sets nextPC = hart.pc + branchOffset(word). isBranchOrJump() (fetch.cpp:49-51) and branchOffset() (fetch.cpp:55-57) are placeholders marked TODO since they need to be implemented later. They return false and 0, so fetch always advances by 4 for this checkpoint.

Additionally, some other things that the write-up also asks fetch to count the fetched instruction in the HART's instruction-retired counter. rising_edge() sets the private flag fetchedRealInstruction (fetch.cpp:105), and falling_edge() calls hart.incrementInstret() (fetch.cpp:133) only when that flag is set. Counting on the falling edge, like the PC, keeps the visible state from changing during the rising phase. NOP bubbles from a parked or faulted HART are not counted. Running the first four fetches on stdio.elf prints instret = 4.

---

## Category C — Pipeline Instruction Structure (2.5 pts)

**Justification:** The Instruction struct in pipeline/pipeline.hpp:8-18 follows Table 5 in the write-up: inst, left, right, result, and disp as uint32_t (4 bytes each), and rd, memop, and aluop as uint8_t (1 byte each). Every field has an explicit default of 0 except inst, which defaults to 0x00000013, a NOP. I was debating on giving every field a default value but I decided to so that an Instruction created any way, like Instruction example; without braces, wouldn't hold uninitialized data that Decode could read by mistake even though we aren't using the other fields. This is just for me in the future when I forget things.

This struct is the object handed between stages. FetchStage keeps two copies: next (fetch.hpp:21), which is written during the rising edge, and current (fetch.hpp:20), which Decode will read. At the start of each rising edge, next is reset to a default bubble (fetch.cpp:72). On a successful fetch, fetch fills only next.inst (fetch.cpp:104) and leaves every other field at its default, since the other fields belong to later stages. On the falling edge, current = next latches the result (fetch.cpp:127), and FetchStage::output() (fetch.cpp:142-144) exposes it as a const reference for the decode stage.

---

## Category D — Branch Predictor Table (3.5 pts)

**Justification:** The BranchPredictor class (branchpredictor.hpp:12-50) implements a branch target buffer keyed on the branch instruction's PC. Each Row (branchpredictor.hpp:15-24) stores a valid flag, the full branch pc as a tag, and a 2-bit history. The table is a vector<Row> sized to Config::bp rows by the constructor (branchpredictor.cpp:6), so -bp 64 gives 64 rows. The constructor also stores Config::bpD, masked to 2 bits, as defaultHistory (branchpredictor.cpp:6).

findRow() (branchpredictor.cpp:12-26) finds the row for a given branch PC. The row index is (pc >> 2) % table.size() (branchpredictor.cpp:18). I shift by 2 because every instruction is 4-byte aligned, so the low two bits of a PC are always 0, and using pc % rows directly would only reach a quarter of the rows. The full PC is stored in the row as a tag. If the row has never been used (!row.valid, a compulsory miss) or holds a different branch that maps to the same index (row.pc != pc, a collision), findRow() overwrites the row with the new PC and the default history (branchpredictor.cpp:19-24). A collision therefore replaces the old entry, which is the behavior the TA confirmed on Discord (direct-mapped, replace the old entry with the new PC and the initial history). This is also how a PC not in the table predicts the -bpD default.

predict() (branchpredictor.cpp:28-35) is what Fetch calls. It returns the prediction for a branch PC from that row's history. When -bp 0 is configured, the table has no rows, and predict() returns false immediately (branchpredictor.cpp:29-31), so prediction is disabled. update() (branchpredictor.cpp:37-45) is for Execute to call later once the real outcome is known, and it also returns early when the table is empty (branchpredictor.cpp:39-41).

In FetchStage, the predictor is held as a reference (fetch.hpp:18) and is called from rising_edge() (fetch.cpp:112). It is a reference because the predictor is shared between Fetch, which predicts, and Execute, which will update, rather than being owned by the fetch stage. The write-up says each HART has its own branch target buffer, so the intent is one predictor object per HART. For this checkpoint only HART 0 runs a fetch stage, so main.cpp:97 creates a single predictor for it.

I tested the predictor in isolation before wiring it into fetch, using a temporary test in main.cpp that is now removed. With the default -bpD 0, the first predict() of an unseen PC returned 0. With -bpD 3, it returned 1. After two taken updates, the prediction was 1. After one not-taken, it stayed 1 (history 0b10). After a second not-taken, it dropped to 0 (history 0b00). With -bp 0, predict() returned 0 without crashing.

---

## Category E — Shift-Register Implementation (0.5 pts)

**Justification:** The 2-bit state is a shift register. shiftInOutcome() (branchpredictor.cpp:51-56) takes the current history and the actual outcome (1 = taken, 0 = not taken) and computes ((history << 1) | taken) & 0b11 (branchpredictor.cpp:55). The old history is shifted left by one, the newest outcome enters at bit 0, and the mask keeps the register at exactly 2 bits so the oldest outcome falls off. There is no if, else if, or switch that lists the four states, and no lookup table of state transitions. update() calls shiftInOutcome() once per resolved branch (branchpredictor.cpp:43).

The prediction is read directly from the register by predictFromHistory() (branchpredictor.cpp:61-65), which extracts the high bit with (history >> 1) & 1 (branchpredictor.cpp:64). States 0b00 and 0b01 predict not taken, and states 0b10 and 0b11 predict taken. This matches the -bpD encoding (0 = strongly not taken through 3 = strongly taken). The TA's reply on Discord confirmed that 0b10 should predict taken. This is a shift register of the last two outcomes, so it is not identical to a classic saturating counter. For example, state 0b10 means the branch was taken and then not taken, and I followed the write-up's explicit shift-register requirement.