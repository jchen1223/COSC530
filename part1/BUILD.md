# BUILD.md

## Requirements
- g++ with C++23 support (developed/tested with g++ 13.3.0)

## Build
From the project root which should be where main exists:
    make

Or you can run the command manually with: 
    g++ -std=c++23 -Wall -Wextra -pthread -I. main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp -o vm
    g++ -std=c++23 -Wall -Wextra main.cpp config/config.cpp registers/registers.cpp memory/memory.cpp -o vm

This produces an executable named `vm`.

## Clean
    make clean