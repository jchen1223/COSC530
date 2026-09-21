/*
* Jeffrey Chen
* 9/20/2026
* Driver code or entry point since all the files are their own dependent file and have no entry point. 
* This runs to show that things work and it compiles fine.
*/

#include <iostream>
#include <vector>
#include "config/config.hpp"
#include "registers/registers.hpp"
#include "memory/memory.hpp"
#include "sign_extend.hpp"

int main(int argc, char** argv) {
    // Parse configuration flags
    Config config = parseConfig(argc, argv);

    // Initialize Memory using config.mem size
    Memory memory(config.mem);

    // Initialize Harts using config and ID
    std::vector<Hart> harts;
    for (uint32_t i = 0; i < config.harts; i++) {
        Hart hart(config, i);
        harts.push_back(hart);
    }

    printConfig(config);
    std::cout << std::endl;

    std::cout << "VM Initialized successfully with " << harts.size() << " hart and " << memory.size() << " bytes of RAM." << std::endl;

    // testing time
    // std::cout << harts[0].getCSRregister(0xC81) << " " << harts[0].getCSRregister(0xC01) << std::endl;

    // testing sign_extend.hpp
    uint32_t test = 0xFFF;
    uint32_t extended = signExtend(test, 11);
    std::cout << "signExtend(0x" << std::hex << test << ", sign bit 11) = 0x" << extended << std::dec << std::endl;

    return 0;
}