# RUBRIC.1.md 

## Compiling and BUILD.md
g++ -std=c++23 -Wall -Wextra main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp -o vm

## Table

| Category | Max | Earned |
| -------- | -------- | -------- |
| A — Build and Structure | 0.5 | 0.5 |
| B — Configuration Parsing and Precedence | 1.0 | 1.0 |
| C — Machine Memory | 0.5 | 0.5 |
| D — Register File and x0 Semantics | 1.5 | 1.5 |
| E — PC and CSRs | 1.0 | 1.0 |
| F — Sign Extension | 0.5 | 0.5 |
| **Total** | **5.0** | **5.0** |


## Category A — Build and Structure
**Files:** main.cpp\
**Justification:** 
So there is the driver code, main.cpp, that runs all the other .cpp files. I made this so it can bundle all the other .cpp files together since they don't have an entry point aka a main. It should print the config settings of everything you give it and confirm that the memory and registers work.

The machine core is split across different folders. So for example, the configuration logic is all under config folder, the register file and Harts are under the registers folder, and lastly the physical memory is under the memory folder.

## Category B — Configuration Parsing and Precedence
**Files:** config.hpp, config.cpp\
**Justification:** 
First thing I did was make a struct called Config that will hold all the data. Inside the struct I already initialized every field to be the default setting therefore if it isn't addressed or specified in the command line interface or the config file, then it will be handled already since it just defaults to those default values.

I feel like I should mention that some units I decided to store as uint64_t instead of uint32_t because of 32 bit can hold approximately around 4 billion before it over flows. And since I need to be able to handle all the suffixes if they are passed through then if Daniel, Marz, or the user passes through '5G' for the memory for example then 5 Gibibyte is larger than 4 billion and thus overflows so I decided to make it uint64_t just to make sure. So for the fields that needs to handles suffixes, I decided to make them uint64_t.

Then I made the a function that returns the Config with it being populated by the command line interface and config file if given. To handle the command line interface, I used argc and argv. The function first makes a config struct which should hold all the default values and then I handle the config file before handling the command line interface. The reason being since we have to follow the precedence of CLI > Config > Default. Then I make the default first so that it can be overwritten by the config, and then that will be overwritten by the command line interface. So once I get the argc and argv, then I loop through it and try to fing the -f flag first to see if it exists because if it does, then we know that there is a config file.

If there is a config file, then I open it using fstream which allows me to open the file. Then I grab the line using the getline() and then I pass it into a string stream object which will allow me to parse the entire string into seperate words or basically seperate strings. I only care about the first two strings because they should be the switch and the value. Whenever I do this, I check if the seperated strings first character is a '#' because if it is then we know that it is a comment, and therefore we can move on or skip. Each time we do an iteration, then we have to clear our string stream and pass in an empty string as a way to clear the string stream buffer of any remaining strings. The reason why we pass in an empty string is because the buffer can have three seperate strings. One being the switch, or what I called the commandToken, and then the value, or I called it the valueToken, and then there is a possibility of an inline comment. If we never clear the buffer, then that will be there for the next string stream parsing and thus would disalign everything. Once we get a switch and its value then we would then pass into the helper function called parseCommand which will also be used for when we have to pass in more switches and values in the command line interface.

Then after we parse through the config file. Then I loop through every command line switch and the value, while make sure everything does has a valid value, and is in range at the end. Then finally, I check the config struct to see if there was ever a -i flag given because if not then we can throw an error.

There are also some helper functions. The checkforHzSuffix and the checkforByteSuffix exists because the values for the switches are given in hz or bytes but also because they can have suffixes so it checks if there are suffixes and converts it into byte or frequency. Then we have the parseCommand which essentially maps the switch and value to be set correctly in the config struct.

## Category C — Machine Memory
**Files:** memory.hpp, memory.cpp\
**Justification:** For the memory class, I also wanted it to be its own seperate thing and thus I made its own class too. Instead of passing the entire Config object into memory, I pass config.mem directly into the Memory(uint64_t size) constructor so Memory only cares about how many bytes to allocate rather than how command-line flags were parsed.

To model physical byte-addressable RAM, I used a std::unique_ptr<uint8_t[]> dynamic array. Originally I thought about using a vector, however, since the requirements require it to be to be not pre-populated. Using a vector would make it pre-populated with zeroes. Therefore I used the unique_ptr dynamic array. I deliberately chose new uint8_t[size] without parentheses so that memory allocation is uninitialized and doesn't incur the performance overhead of zero-filling, and also because each memory address should address a byte. A byte being 8 bits therefore we use uint8_t. I do realize that I use new and that it is following convention to use delete or to handle the new keyword since we are allocating from the heap and not the stack. The reason why I use new in the first place to is because allocating on the stack could run into some issues since we are allocating a large data structure that needs to hold size and size can be given as a number very small to a very large number, like for example 4 gibibyte which is around 4 billion, so there would be like 4 billion slots for the unique ptr. So if I were to do this on the stack, we could see a potential stack overflow so I handled everything by allocating memory from the heap. As for why I didn't implement a destructor or a way to handle the delete is because unique ptr already handles it when it goes out of scope which would be redundant if I also made one since it'll do the same thing. Also, one more thing is that since the Memory object holds a unique pointer, the copy construction and copy assignment are automatically disabled by the compiler so it can prevent accidental copies.

For reading and writing, I implemented bounds checking on every single access for readByte and writeByte so that if an access attempts to go out of bounds beyond memSize, it throws a std::out_of_range exception. I also included a size() function so other modules can query total allocated RAM size cleanly. That way it can also be similiar to a vector. The goal was to try to mimic a vector without using a vector.

## Category D — Register File and x0 Semantics
**Files:** registers.hpp: lines 10-35, registers.cpp: lines 13-44.\
**Justification:** I implemented the general-purpose registers inside a Registers class using a fixed-size std::array<uint32_t, 32>. All 32 registers are initialized to 0 upon creation.

To strictly enforce RISC-V x0 semantics, where register x0 is hardwired to 0. In the write(), I first check if the index is valid and if not then it throws a std::out_of_range if out of bounds. If the index is 0, the function simply returns immediately without writing anything. In read(), I again check the bounds, and if the index is 0, it explicitly returns 0 even though the value of regs[0] or x0 should be 0. I did this because if I am not mistaken we should enforce that all writes to the x0 register is discarded but also reads to the x0 register is enforced to be 0. I think that's what the semicolon seperating everything means.

Whatever if my interpretation is right or wrong, it would guarantee that even if a bug or edge case were to somehow mutate regs[0], though unlikely, reading x0 will still always give us 0. 

## Category E — PC and CSRs
**Files:** registers.hpp: lines 37-72, registers.cpp: lines 46-182\
**Justification:** I created a Hart class to manage hardware thread execution state, which holds the 32 general-purpose registers, the Program Counter, and the Control and Status Registers.

The Hart constructor accepts (Config config, uint32_t hart_id). It sets mhartid to hart_id and checks whether the MMU is enabled based on config.mmu.

For CSR reads and writes (getCSRregister and setCSRregister), I mapped each CSR hexadecimal addresses while following the rules.

- mhartid (0xF14): The Hardware thread ID and how it is read-only. I gave it the iterator of the for loop for its ID.
- satp (0x180): Supervisor address translation/protection. This one was a little confusing but it always default to 0. However, If the MMU is enabled, then writing updates satp; otherwise it remains hardwired to 0.
- cycle / cycleh (0xC00 / 0xC80): Lower and upper 32 bits of execution cycles.
- time / timeh (0xC01 / 0xC81): Lower and upper 32 bits of UNIX system time in seconds.
- instret / instreth (0xC02 / 0xC82): Lower and upper 32 bits of retired instructions count.

To enforce read-only semantics on CSRs like mhartid, cycle, time, and instret, calling setCSRregister on these addresses throws a std::runtime_error, giving us an illegal instruction exception. I also implemented updateTimeRegisters() to populate time and timeh with real UNIX epoch seconds, as well as incrementTickCycle() and incrementInstret() to overflow into the their higher version. However, it isn't fully flushed out as like the incrementInstret() still needs to handle the cases where it increments the counter even if there is a branch misprediction. The reason as to why I implemented it is because it just makes sense that there should be some way for those register to be updated. Also because, for the time and timeh CSR registers. I called the updateTimeRegisters() when they are first created in the constructor but it didn't sit right with me how if you called it later then the time could be wrong so I decided to put it in the getCSRregister() and so right before it returns it, it would do the calculation and update the time and timeh registers so it would be more accurate.

## Category F — Sign Extension
**Files:** sign_extend.hpp\
**Justification:** I implemented sign extension inside sign_extend.hpp as a single inline function to allow header-only usage across different source files without linker redefinition errors.

I explicitly used unsigned literals, like 1u and 0u, instead of standard signed integers, which are the normal 1 and 0. This is because if you perform left-shifts or underflow subtractions on signed integers, you run into undefined behavior or unwanted implicit type promotions. So in other words, I use the unsigned integers to be able to have underflow happen.

So the very first thing we do in the funciton is isolate the sign bit position using 1u << signBitPos. We store that into signMask. Then we make the lowMask by signMask - 1u and ORing it to the signMask to generate a mask of all 1s for bits 0 up through signBitPos. This keeps the original payload and sign bit intact while sanitizing any dirty upper bits. Then for the highMask, we use the NOT operator on the lowMask to get the bit region that needs extension. Then we extract the sign bit and use unsigned underflow (0u - bit) to broadcast either all 1s or all 0s to basically get the sign extension portion again. Finally, we return (value & lowMask) | (sign & highMask) to merge the value with the extended upper sign bits.

The reason why we sanitize the lower bits is because there could be a case where a value passed through can have additional bits being 1 past the signBitPos so this way, this sanitization will handle that. Even though this case is unlikely and highly depends on the user. I think it'll be useful for me to use in the future since I will probably forget.