*I recommend using the config -hz 1M when you test these to speed it up*

amo.elf: tests AMOADD.W, LR.W, SC.W, atomic return values, memory updates
- 1 Hart: prints "C", returns 0
- 2 Harts: prints "CC", returns 0
- 3 Harts: prints "CCC", returns 0

branch.elf: tests Arithmetic, loops, branches, dependencies. Verifies that summing numbers 1 - 15 = 120
- 1 Hart: prints "B", returns 9
- 2 Harts: prints "BB", returns 9
- 3 Harts: prints "BBB", returns 9

hello.elf: tests LBU, branchs, jumps, putchar, exit.
- 1 Hart: prints "Hello, world!", returns 0
- 2 Harts: prints "HHeelllloo,,  wwoorrlldd!!", returns 0
- 3 Harts: prints message 3x, returns 0

illegal_instruction: detects 0xFFFFFFFF, parks hart.
- 1-3 Harts: no output, returns 1

malloc.elf: memory readback
- 1 Hart: prints "MALLOC PASS", returns 0
- 2 Harts: prints "MMAALLLLOOCC  PPAASSSS", returns 0
- 3 Harts: prints x3, returns 0

mmu.elf: tests if -mmu on option works, SATP, translation, page tables
- 1 Hart: prints "MMU PASS", returns 0
- 2 Harts: prints "MMMMUU  PPAASSSS", returns 0
- 3 Harts: prints "MMMMMMUUU   PPPAAASSSSSS", returns 0

multihart.elf: hart_status, start_hart, parking
- 1 Hart: "MULTIHART SKIP", returns 0
- 2 Harts: "MULTIHART PASS", returns 0
- 3 Harts: "MULTIHART PASS", returns 0

nothing.elf: minimal startup, empty main, exits
- 1-3 harts: No output, returns 0

page.elf: loads and stores addresses separated by 4 KB page boundary
- 1 Hart: "PAGE PASS", returns 0
- 2 Harts: "PPAAGGEE PPAASSSS", returns 0
- 3 Harts: "PPPAAAGGGEEE PPPAAASSSSSS", returns 0

pipeline_fetch.elf: PC progression, JAL, BEQ, BNE
- 1 Hart: "PIPELINE_FETCH PASS", returns 0

pipeline_decode.elf: R/I/S/B/U/J decoding, register operands, immediates 
- 1 Hart: "PIPELINE_DECODE PASS", returns 0

pipeline_execute.elf: ALU operations, signed/unsigned cmoparisons, shift, branches
- 1 Hart: "PIPELINE_EXECUTE PASS", returns 0

pipeline_memory.elf: Byte/word loads and stores, sign extension, AMOADD.W, LR.W, SC.W
- 1 Hart: "PIPELINE_MEMORY PASS", returns 0

pipeline_writeback.elf: Register writes, x0, CSR instructions, satp
- 1 Hart: "PIPELINE_WRITEBACK PASS", returns 0

smoke.elf: basic ADDI and exit system calls
- 1 Hart: "A", returns 7
- 2 Harts: "AA", returns 7
- 3 Harts: "AAA", returns 7

symbols.elf: ELF data initialization
- 1 Hart: "SYMBOLS PASS", returns 0
- 2 Harts: "SSYYMMBBOOLLSS PPAASSSS", returns 0
- 3 Harts: "SSSYYYMMMBBBOOOLLLSSS PPPAAASSSSSS", returns 0