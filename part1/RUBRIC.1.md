# RUBRIC.1.md 

## Compiling and BUILD.md
g++ -std=c++23 -Wall -Wextra -pthread -I. main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp -o vm

## Category A — Build and Structure
**Files:** main.cpp\
**Self-assessed step:** A1\
**Justification:** So this is the driver code that runs all the other .cpp files. I made this so it can bundle all the other .cpp files together since they don't have an entry point aka a main. It should print the config settings of everything you give it and confirm that the memory and registers work.

## Category B — Configuration Parsing and Precedence
**Files:** config.hpp, config.cpp\
**Self-assessed step:** B1\
**Justification:** First thing I did was make a struct called Config that will hold all the data. Inside the struct I already initialized every field to be the default setting therefore if it isn't addressed or specified in the command line interface or the config file, then it will be handled already since it just defaults to those default values.

I feel like I should mention that some units I decided to store as uint64_t instead of uint32_t because of 32 bit can hold approximately around 4 billion before it over flows. And since I need to be able to handle all the suffixes if they are passed through then if Daniel, Marz, or the user passes through '5G' for the memory for example then 5 Gibibyte is larger than 4 billion and thus overflows so I decided to make it uint64_t just to make sure. So for the fields that needs to handles suffixes, I decided to make them uint64_t.

Then I made the a function that returns the Config with it being populated by the command line interface and config file if given. To handle the command line interface, I used argc and argv. The function first makes a config struct which should hold all the default values and then I handle the config file before handling the command line interface. The reason being since we have to follow the precedence of CLI > Config > Default. Then I make the default first so that it can be overwritten by the config, and then that will be overwritten by the command line interface. So once I get the argc and argv, then I loop through it and try to fing the -f flag first to see if it exists because if it does, then we know that there is a config file.

If there is a config file, then I open it using fstream which allows me to open the file. Then I grab the line using the getline() and then I pass it into a string stream object which will allow me to parse the entire string into seperate words or basically seperate strings. Whenever I do this, I check if the seperated strings first character is a '#' because if it is then we know that it is a comment, and therefore we can move on or skip. Each time we do an iteration, then we have to clear our string stream and pass in an empty string as a way to clear the string stream buffer of any remaining strings. The reason why we pass in an empty string is because the buffer can have three seperate strings. One being the switch, or what I called the commandToken, and then the value, or I called it the valueToken, and then there is a possibility of an inline comment. If we never clear the buffer, then that will be there for the next string stream parsing and thus would disalign everything. Once we get a switch and its value then we would then pass into the helper function called parseCommand which will also be used for when we have to pass in more switches and values in the command line interface.

Then after we parse through the config file. Then I loop through every command line switch and the value, while make sure everything does has a valid value, and is in range at the end. To make sure I don't 


## Category C — Machine Memory
**Files:** memory.hpp, memory.cpp\
**Self-assessed step:** C1\
**Justification:** 

## Category D — Register File and x0 Semantics
**Files:** registers.hpp, registers.cpp\
**Self-assessed step:** D1\
**Justification:** 

## Category E — PC, Stack Pointer, and CSRs
**Files:** registers.hpp, registers.cpp\
**Self-assessed step:** E1\
**Justification:** 

## Category F — Sign Extension
**Files:** sign_extend.hpp\
**Self-assessed step:** F1\
**Justification:** 