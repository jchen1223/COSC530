#include "config.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace std;

/* 
 * QUESTIONS TO ASK IN OFFICE HOURS
 * 1. Are we allowed to use uint64_t?
 * 2. Are we allowed to use the std library?
 * 3. Is there a way to check the C++ version being used in the compiler?
 * 4. Is there going to be some weird formatting for the config file? I.e. comment first before the switch and the value?
 * 5. Double check the output with -f "" basically no config file given.
*/

void printConfig(const Config& config) {
    cout << "Configuration:" << endl;
    cout << "  File: " << config.file << endl;
    cout << "  ELF file: " << config.elf_file << endl;
    cout << "  Output file: " << config.output_file << endl;
    cout << "  RV32M extension: " << (config.m ? "on" : "off") << endl;
    cout << "  RV32A extension: " << (config.a ? "on" : "off") << endl;

    cout << "  Memory size: " << config.mem << " bytes" << endl;
    cout << "  Number of harts: " << config.harts << endl;
    cout << "  Cycle frequency: " << config.cycleFrequency << " Hz" << endl;
    cout << "  Cache levels: " << config.cacheLevels << endl;
    cout << "  L1 cache type: " << config.c1 << endl;
    cout << "  L2 cache type: " << config.c2 << endl;
    cout << "  L3 cache type: " << config.c3 << endl;
    cout << "  L1 cache size: " << config.cS1 << " bytes" << endl;
    cout << "  L2 cache size: " << config.cS2 << " bytes" << endl;
    cout << "  L3 cache size: " << config.cS3 << " bytes" << endl;

    cout << "  L1 cache block size: " << (1 << config.cB1) << " bytes" << endl;
    cout << "  L2 cache block size: " << (1 << config.cB2) << " bytes" << endl;
    cout << "  L3 cache block size: " << (1 << config.cB3) << " bytes" << endl;

    cout << "  L1 cache associativity: " << config.c1 << endl;
    cout << "  L2 cache associativity: " << config.c2 << endl;
    cout << "  L3 cache associativity: " << config.c3 << endl;

    cout << "  L1 cache write policy: " << config.cW1 << endl;
    cout << "  L2 cache write policy: " << config.cW2 << endl;
    cout << "  L3 cache write policy: " << config.cW3 << endl;

    cout << "  L1 cache eviction policy: " << config.cE1 << endl;
    cout << "  L2 cache eviction policy: " << config.cE2 << endl;
    cout << "  L3 cache eviction policy: " << config.cE3 << endl;

    cout << "  Cache coherency: " << config.cC << endl;

    cout << "  Branch predictor table size: " << config.bp << " rows" << endl;
    cout << "  Branch predictor default prediction: " << config.bpD << endl;
    cout << "  MMU state: " << config.mmu << endl;
    cout << "  TLB slots: " << config.tlb << endl;
    cout << "  TLB eviction policy: " << config.tlbE << endl;
    return;
}

// This helper function is used to handle the suffixes for hz and frequency.
uint64_t checkForHzSuffix(const string& str) {
    uint64_t value = 0;
    if (str.empty()) {
        throw runtime_error("Invalid frequency value: ");
    }
    if (str.back() == 'k' || str.back() == 'K') {
        value = stoull(str.substr(0, str.size() - 1)) * 1000;
    } else if (str.back() == 'm' || str.back() == 'M') {
        value = stoull(str.substr(0, str.size() - 1)) * 1000 * 1000;
    } else if (str.back() == 'g' || str.back() == 'G') {
        value = stoull(str.substr(0, str.size() - 1)) * 1000 * 1000 * 1000;
    } else {
        value = stoull(str);
    }
    return value;
}  

// This helper function is used to handle the suffixes the user might provide for 
// -mem and cache size.
uint64_t checkForByteSuffix(const string& str) {
    uint64_t value = 0;
    if (str.empty()) {
        throw runtime_error("Invalid memory or cache size value: ");
    }
    if (str.back() == 'k' || str.back() == 'K') {
        value = stoull(str.substr(0, str.size() - 1)) * 1024;
    } else if (str.back() == 'm' || str.back() == 'M') {
        value = stoull(str.substr(0, str.size() - 1)) * 1024 * 1024;
    } else if (str.back() == 'g' || str.back() == 'G') {
        value = stoull(str.substr(0, str.size() - 1)) * 1024 * 1024 * 1024;
    } else {
        value = stoull(str);
    }
    return value;
}  

// This helper function removes the '-' in front of the command token 
// so that we can use the parseCommand helper function
string removeDashFlag(const string& flag) {
    if (!flag.empty() && flag[0] == '-') {
        return flag.substr(1);
    }
    return flag;
}

// This function parses the command token and value token and updates the configuration accordingly.
void parseCommand(const string& commandToken, const string& valueToken, Config& config) {
    // When parsing the commands, need to make them convert from string to the appropriate type
    if (commandToken == "f") {
        config.file = valueToken;
    } 
    else if (commandToken == "i") {
        config.elf_file = valueToken;
    } 
    else if (commandToken == "o") {
        config.output_file = valueToken;
    }

    else if (commandToken == "m") {
        if (valueToken == "on") {
            config.m = true;
        } else if (valueToken == "off") {
            config.m = false;
        } else {
            throw runtime_error("Invalid value for RV32M extension: " + valueToken);
        }
    }
    else if (commandToken == "a") {
        if (valueToken == "on") {
            config.a = true;
        } else if (valueToken == "off") {
            config.a = false;
        } else {
            throw runtime_error("Invalid value for RV32A extension: " + valueToken);
        }
    }

    else if (commandToken == "mem") {
        config.mem = checkForByteSuffix(valueToken);
    }
    else if (commandToken == "harts") {
        uint32_t harts = static_cast<uint32_t>(stoi(valueToken));
        if (harts < 1 || harts > 16) {
            throw runtime_error("Invalid number of harts: " + valueToken);
        }
        config.harts = harts;
    }
    else if (commandToken == "hz") {
        config.cycleFrequency = checkForHzSuffix(valueToken);
    }
    else if (commandToken == "cL") {
        config.cacheLevels = static_cast<uint32_t>(stoi(valueToken));
    }

    /* Cache type can be dm (direct-mapped), sa,<ways exponent> (set-associative), or fa (fully-associative) */
    else if (commandToken == "c1") {
        config.c1 = valueToken;
    }
    else if (commandToken == "c2") {
        config.c2 = valueToken;
    }
    else if (commandToken == "c3") {
        config.c3 = valueToken;
    }
    else if (commandToken == "cS1") {
        config.cS1 = checkForByteSuffix(valueToken);
    }
    else if (commandToken == "cS2") {
        config.cS2 = checkForByteSuffix(valueToken);
    }
    else if (commandToken == "cS3") {
        config.cS3 = checkForByteSuffix(valueToken);
    }
    else if (commandToken == "cB1") {
        config.cB1 = static_cast<uint32_t>(stoi(valueToken));
    }
    else if (commandToken == "cB2") {
        config.cB2 = static_cast<uint32_t>(stoi(valueToken));
    }
    else if (commandToken == "cB3") {
        config.cB3 = static_cast<uint32_t>(stoi(valueToken));
    }
    else if (commandToken == "cW1") {
        config.cW1 = valueToken;
    }
    else if (commandToken == "cW2") {
        config.cW2 = valueToken;
    }
    else if (commandToken == "cW3") {
        config.cW3 = valueToken;
    }
    else if (commandToken == "cE1") {
        config.cE1 = valueToken;
    }
    else if (commandToken == "cE2") {
        config.cE2 = valueToken;
    }
    else if (commandToken == "cE3") {
        config.cE3 = valueToken;
    }
    else if (commandToken == "cC") {
        config.cC = valueToken;
    }

    else if (commandToken == "bp") {
        config.bp = static_cast<uint32_t>(stoi(valueToken));
    }
    else if (commandToken == "bpD") {
        config.bpD = static_cast<uint32_t>(stoi(valueToken));
    }
    else if (commandToken == "mmu") {
        config.mmu = valueToken;
    }
    else if (commandToken == "tlb") {
        config.tlb = static_cast<uint32_t>(stoi(valueToken));
    }
    else if (commandToken == "tlbE") {
        config.tlbE = valueToken;
    }
    else {
        throw runtime_error("Unknown configuration key: " + commandToken);
        return;
    }

    return;
}

Config parseConfig(int argc, char** argv) {
    /* Configuration Precedence
    * 1. Command line switch
    * 2. Configuration file
    * 3. Default value
    * */

    // Make default configuration file
    Config config;

    // First goal is to loop through all the arguments in the command line and try to find the "-f" flag.
    // This way we can do the configuration file first before processing command line arguments.
    // The default values are handled in the struct's initialization.
    for (int i = 1; i < argc; i++) {
        if (string(argv[i]) == "-f") {
            // i should be the -f flag
            // i + 1 should be the file path.
            if (i + 1 >= argc || string(argv[i + 1]).empty()) {
                throw runtime_error("Missing or empty value for -f switch.");
            }
            config.file = argv[i + 1];
            i++;
        }
    }

    // Handle reading from a configuration file if specified
    if (!config.file.empty()) {
        ifstream configFile(config.file);

        // Check if the file is open, otherwise print an error message
        if (configFile.is_open()) {

            // Read configuration from the file
            string line;
            stringstream ss;
            while (getline(configFile, line)) {
                // Blank lines, whitespaces, and comments are ignored.

                // Skip completely blank lines or lines with just a newline
                if (line.empty()) {
                    ss.clear();
                    continue;
                }

                // stringstream is white space deliminated meaning now we don't have to 
                // handle the whitespace parsing manually
                ss << line;

                // we can extract the words, check if the words are 
                // starting with hashtag and if so we skip the entire line

                // extract two tokens, one the command, the other the value.

                // ASSUMPTION: The line doesn't have a comment in front of the command and a value.
                // we'll also need the if statement in case there is only one string on the line.
                string commandToken;
                string valueToken;
                if (ss >> commandToken >> valueToken) {
                    // Check if the command token starts with a hashtag, indicating a comment
                    if (commandToken[0] == '#') {
                        ss.str("");
                        ss.clear();
                        continue;
                    }
                } else {
                    // Otherwise there is no "key value" pair for the command token and the value token.
                    // Therefore it is a comment.
                    ss.clear();
                    continue;
                }

                // Check for f, i, and o flags, if found then throw error.
                if (commandToken == "f" || commandToken == "i" || commandToken == "o") {
                    throw runtime_error("Configuration file contains unsupported flag: " + commandToken);
                } else {
                    // Otherwise parse the command and update the config struct.
                    // cout << "test 1" << endl;
                    parseCommand(commandToken, valueToken, config);
                    // printConfig(config);
                }

                // clear the stream for next input.
                // this way we can remove the comment inside the line too.
                ss.str(""); 
                ss.clear();
            }
            configFile.close();

        } else {
            throw runtime_error("Failed to open configuration file: " + config.file);
        }

        // close file after we finish.
        configFile.close();
    }

    // After processing the configuration file, we can now process any remaining command line arguments.
    for (int i = 1; i < argc; i++) {
        string switchToken = argv[i];

        // Skip the -f flag and its argument 
        if (switchToken == "-f") {
            i++; // Skip config filename
            continue;
        }

        // Validate that the switch is a flag starting with '-'
        if (switchToken[0] != '-') {
            throw runtime_error("Fatal Error: Invalid argument format (expected flag starting with '-'): " + switchToken);
        }

        // Ensure a value token exists after the flag
        if (i + 1 >= argc) {
            throw runtime_error("Fatal Error: Missing value for switch: " + switchToken);
        }

        string valueToken = argv[i + 1];

        // Ensure the value token isn't accidentally another flag 
        // the -o flag is an exception since you can pass in "-o -" where "-o" is the switch and "-" is the value.
        if (valueToken[0] == '-' && switchToken != "-o") {
            throw runtime_error("Fatal Error: Missing value for switch '" + switchToken + "' (found next flag '" + valueToken + "').");
        }

        // Parse valid key-value pair
        string commandToken = removeDashFlag(switchToken);
        parseCommand(commandToken, valueToken, config);
        // Skip value token since every other iteration should be the command token or the switch.
        i++; 
    }

    if (config.elf_file.empty()) {
        throw runtime_error("Fatal Error: Missing required input ELF file (-i switch).");
    }
 
    // cout << "end test" << endl;
    // printConfig(config);

    return config;
}