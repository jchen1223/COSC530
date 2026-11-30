# RUBRIC.7.md — Part VII: Writeback Stage

## Files referenced in this write-up

* writeback/writeback.hpp
* writeback/writeback.cpp
* main.cpp (driver: five stage threads per HART on one barrier)
* registers/registers.hpp (one new ParkReason value, Stopped)
* fetch/fetch.hpp, fetch/fetch.cpp (Part III files, falling_edge() got an optional fourth input, serializing)
* makefile (writeback/writeback.cpp added to SRCS, makefile:17)
* registers/registers.cpp (Part I and III file, unchanged, cited because writeback commits through Registers::write())

**About the ABI.** The grading rubric's E1 line describes start_hart as a1 = entry PC, a2 = argument (into the target's a0), returning 0 on success. The write-up says a1 = SATP, a2 = entry PC, a3 = opaque value (into the target's a3), returning 1 on success and 0 on failure, and it says stop_hart stops only the caller and takes no parameters. The TA (Daniel Joy) confirmed in the class Discord that the write-up takes precedence over the older rubric text, so this submission follows the write-up (Table 8 and the "HART Start/Stop System Calls" section).

---

## Score Summary

| Category                                        | Max      | Self-Assessed |
| ----------------------------------------------- | -------- | ------------- |
| A — Build and Structure                         | 0.5      | 0.5           |
| B — Register Writeback and x0 Semantics         | 2.0      | 2.0           |
| C — Syscall Interface and Dispatch (ABI)        | 2.0      | 2.0           |
| D — Core Syscalls (exit/putchar/getchar)        | 2.0      | 2.0           |
| E — Multi-HART Bootstrapping                    | 2.5      | 2.5           |
| F — Termination and Determinism                 | 1.0      | 1.0           |
| **Total**                                       | **10.0** | **10.0**      |

---

## How the writeback stage is organized

The work of one clock tick is split over two classes. WritebackStage (writeback.cpp:14-197) exists once per HART. Its rising edge copies the MEM/WB latch and, for an ECALL, records the syscall number and arguments, and its falling edge commits the result. It changes nothing visible on the rising edge. Machine (writeback.cpp:204-462) exists once for the whole virtual machine. Between the two edges it decides the result of every system call in ascending HART id (serviceSyscalls), and after the falling edges it applies stop_hart and start_hart and checks whether the program has ended via endOfTick(). This is the same two-phase pattern as the earlier parts. The only new rule is that anything touching another HART or the outside world is decided by exactly one thread, while all the other threads wait at the barrier.

---

## Category A — Build and Structure (0.5 pts)

**Justification:** The writeback stage is in its own folder with one header and one source file, writeback/writeback.hpp and writeback/writeback.cpp. The makefile lists writeback/writeback.cpp in SRCS (makefile:17), and main.cpp includes writeback/writeback.hpp and builds one WritebackStage per HART inside HartPipe (main.cpp:97). The project builds with g++ -std=c++23 -Wall -Wextra with no warnings and no errors. The only libraries are the C++ standard library (<thread>, <barrier>, <mutex>, <atomic>) and the POSIX headers <poll.h> and <unistd.h>, so there are no external dependencies. Every integer is a fixed-width type (uint8_t, uint32_t, int32_t). The syscall number is kept as a uint32_t and compared against constexpr uint32_t constants (writeback.hpp:37-44), so it is never narrowed. The HART id from a0 is converted to an int32_t once (writeback.cpp:338) and is range-checked before it is used as an index (writeback.cpp:339).

---

## Category B — Register Writeback and x0 Semantics (2.0 pts)

**Justification:** WritebackStage::rising_edge() copies the MEM/WB latch into current (writeback.cpp:115), and falling_edge() commits that copy with hart.registers.write(current.rd, current.result) (writeback.cpp:182). That one call is the only way a result gets into the register file, so the write happens on the falling edge, after decode has read the register file on the rising edge, as the write-up's data-hazard section requires. The latch is copied on the rising edge so it does not matter that the memory stage replaces its latch later in the same tick. The write goes through Registers::write() from Part I and the stage never touches the register array directly.

Writeback does not test for x0 anywhere. Registers::write() discards a write to index 0 (registers.cpp:22-24) and Registers::read() always returns 0 for index 0 (registers.cpp:34-36). Branches, stores and bubbles carry rd = 0, so writeback "always writes" for them and the write lands on x0 and disappears (writeback.cpp:148-149). The stage does not force rd to 0 itself, it relies on the rd that decode already set. A LOAD commits the value that the memory stage folded into result in Part VI, and AMO, LR and SC work the same way, so writeback commits result for all of them.

An ECALL has rd = 0 and no meaningful result, so its falling edge does not write result at all. It writes only the system call's return value, and only to a0 (writeback.cpp:168-179). The six CSR instructions are also finished here. Decode packed their operands in Part IV. They are decoded in decodeCsr() (writeback.cpp:43-107). The old CSR value is read on the rising edge and goes to rd through the same Registers::write() call (writeback.cpp:162), and the new value is written to the CSR on the falling edge (writeback.cpp:163-165). csrrw and csrrwi always write, and csrrs, csrrc, csrrsi and csrrci write only when the rs1 field is not zero, so csrr rd, csr is a pure read that is legal on a read-only CSR. An unknown CSR number, or a write to a read-only CSR, commits nothing and parks the HART as an illegal instruction (writeback.cpp:75-78, 101-104, 156-158).

---

## Category C — Syscall Interface and Dispatch (ABI) (2.0 pts)

**Justification:** An ECALL is recognized in the writeback stage by its exact encoding, 0x00000073 (writeback.hpp:50-55, writeback.cpp:130). Decode turns EBREAK into a bubble, so nothing else can match. On the rising edge the stage reads the syscall number from a7 (x17) and the arguments from a0 through a6 (x10 through x16) (writeback.cpp:133-141). These are the registers of the write-up's application binary interface, and the six implemented calls only use a0 through a3.

Machine::serviceSyscalls() dispatches with one switch on the a7 value (writeback.cpp:341-396). exit, putchar, getchar, start_hart, stop_hart and hart_status each have their own case, with the numbers from the write-up's table: 0x00, 0x10, 0x11, 0x20, 0x21 and 0x22 (writeback.hpp:37-44). Any other number reaches the default case, which returns 0xDEADBEEF (writeback.cpp:393-395, with the constant at writeback.hpp:47), so an unknown call is handled without a crash and without falling through. The custom range 0x1000 to 0x1FFF is not used by this machine, so it gets the same answer. The result is stored with setReturn() between the edges and written to a0 on the falling edge (writeback.cpp:175-177). Only a0 is written, and every other register is untouched by an ECALL. The ECALL is captured in the writeback stage (writeback.cpp:113-143), and the Machine only decides the answer.

---

## Category D — Core Syscalls (exit/putchar/getchar) (2.0 pts)

**Justification:** exit sets the halt flag and records a0 as the exit code (writeback.cpp:342-349), and main() returns that code, so the ISA can read it (main.cpp:358). putchar writes the low 8 bits of a0 (value & 0xFF) to standard output, or to the -o file when one was given (writeback.cpp:242-247, 351-353). The Machine constructor opens that file, and an empty name or "-" means standard output (writeback.cpp:204-212). Each byte is flushed at once, so the output is complete however the machine ends. getchar takes one byte of standard input into a0, as a value from 0 to 255 (writeback.cpp:252-265, 355-357). It does not block. poll() with a zero timeout asks whether a byte is ready, and read() on file descriptor 0 takes it. If no byte is ready, at the end of the input, or with standard input closed, a0 is -1 (0xFFFFFFFF).

putchar and getchar hold the same std::mutex (writeback.hpp:173, writeback.cpp:243 and 253), so the characters of one call can never be split by another call. All system calls are also run one at a time by the Machine in ascending HART id (see Category F). main.cpp writes to standard error only when something fails, so the graded output on standard output is exactly the program's own output and no debug text.

---

## Category E — Multi-HART Bootstrapping (start_hart/stop_hart) (2.5 pts)

**Justification:** start_hart takes the HART id in a0, the SATP value in a1, the entry PC in a2 and an opaque value in a3, and it returns 1 when the HART is started and 0 when it is not (writeback.cpp:359-373). The call is accepted only when the id is valid and that HART is parked. The id is compared as a signed number, so a negative id and an id greater than or equal to the number of HARTs (-harts) both return 0 (writeback.cpp:338-339). A start_hart on a HART that is already running also returns 0 and changes nothing (writeback.cpp:360-362). stop_hart on a dormant HART cannot happen, because a parked HART only fetches NOPs and so never executes an ECALL, and stop_hart always acts on its caller. A HART that was stopped, or that parked because of a fault, may be started again, and it restarts at the new PC (writeback.cpp:364-371).

The wake is phase aligned. serviceSyscalls() only records the request in the target's pending entry (writeback.cpp:365-368). Machine::endOfTick() applies it after every falling edge and before the next rising edge (writeback.cpp:417-426). It sets SATP through Hart::setCSRregister(0x180, ...), sets the PC, writes the opaque value into a3 through Registers::write(), and clears the parked flag. The target HART has been fetching bubbles until then, so its decode stage never races the update, and it fetches the new PC on the next rising edge. With -mmu off, setCSRregister ignores the SATP value so it stays 0, and with SATP.MODE = 0 the new PC is a physical address.

stop_hart has no parameters and stops the HART that called it (writeback.cpp:375-381). The HART is parked with the new reason ParkReason::Stopped (registers.hpp:48) at the end of the tick (writeback.cpp:406-408), and everything younger than the ECALL is dropped so it cannot run (see Category F). A HART may stop itself, which is the normal case. hart_status returns -1 for a HART that does not exist, 0 for a running HART, 1 for a HART stopped by stop_hart, 2 for an AMO or STORE page fault, 3 for a LOAD page fault, 4 for a FETCH page fault, 5 for an illegal instruction, and 6 for an access fault (writeback.cpp:268-297, 383-391), using the ParkReason values that Parts III and VI already store. If two calls in the same tick involve the same HART, they are handled in ascending HART id, so the first one wins and the result is the same on every run (writeback.cpp:321-397).

---

## Category F — Termination and Determinism (1.0 pts)

**Justification:** The machine ends when any HART calls exit (writeback.cpp:342-349), or when no HART is left running (writeback.cpp:433-451). An exit ends the whole machine and not only the caller. When nothing is left running, the exit code is 0 if every HART was stopped by stop_hart, and 1 if any HART is parked by a fault or an illegal instruction, which matches what the TA said in the class Discord.

Shutdown never leaves a thread waiting on the barrier. A dormant HART keeps all five of its threads, and they keep arriving at the barrier, so the number of threads that the barrier expects never changes. The halt flag is changed only by the coordinator thread (HART 0's fetch thread) while every other thread is waiting (writeback.cpp:345-348, 448-450, main.cpp:277-287), and every thread tests it right after the last arrival of the tick (main.cpp:288-294). All threads therefore see the same value in the same tick and return together, and main() joins them (main.cpp:349-351). A stage that throws does not leave its thread either. Instead, the error is recorded, the thread goes on to the barrier, and the machine halts with exit code 1 at the end of the tick (main.cpp:133-144, 163-183 and 277-287).

Same-tick side effects are ordered. serviceSyscalls() walks the HARTs from 0 upward (writeback.cpp:321) and runs on that one thread between two barrier arrivals while all the other threads wait (main.cpp:191-202), so putchar, getchar, start_hart, stop_hart, hart_status and exit in one tick always happen in ascending HART id, whatever the ISA does with the threads. It keeps its own copy of which HARTs are parked (writeback.cpp:313-319), so a later HART sees the effect of an earlier HART in the same tick. Finally, an ECALL and a CSR instruction do their work in writeback, three stages after fetch, so that the driver drops the instruction that was fetched behind them (main.cpp:109-129, fetch.cpp:132-143). This keeps a younger instruction from running before a stop_hart or a CSR write has taken effect.

---

## Known limitations and probably future fixes

The clock is not slowed down to the -hz setting, because the write-up says that latency does not have to be simulated. The machine is slow because every tick needs six barrier arrivals for 5 x HARTs threads, so the makefile builds with -O2. stdio.elf spends about 50 seconds initializing its 512 KB heap before it prints the first prompt. Only the writeback side effects are ordered by HART id. Memory accesses of different HARTs in the same tick are ordered by the Part VI locks, so two HARTs that race on one address without an AMO can see a different order from one run to the next. The exit code when some HARTs stopped and others faulted is 1. getchar uses poll() and read(), so it needs a POSIX system.