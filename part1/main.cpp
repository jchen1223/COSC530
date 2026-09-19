#include <iostream>
#include <vector>
#include "config/config.hpp"
#include "registers/registers.hpp"
#include "memory/memory.hpp"

int main(int argc, char** argv) {
    // 1. Parse configuration flags
    Config config = parseConfig(argc, argv);

    // 2. Initialize Memory using config.mem size
    Memory memory(config.mem);

    // 3. Initialize Harts using config and ID
    std::vector<Hart> harts;
    for (uint32_t i = 0; i < config.harts; i++) {
        Hart hart(config, i);
        harts.push_back(hart);
    }

    std::cout << std::endl;
    printConfig(config);
    std::cout << std::endl;

    std::cout << "VM Initialized successfully with " 
              << harts.size() << " hart(s) and " 
              << memory.size() << " bytes of RAM.\n";



    return 0;
}