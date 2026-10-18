#ifndef BRANCH_PREDICTOR_HPP
#define BRANCH_PREDICTOR_HPP

#include <cstdint>
#include <vector>

// Branch predictor helpers. The 2-bit history is a shift register:
// 0b00 = strongly not taken.
// 0b01 = weakly not taken.
// 0b10 = weakly taken.
// 0b11 = strongly taken.
class BranchPredictor {
    private:
        // One table row: the branch's own address plus its 2-bit history.
        struct Row {
            // this checks if the row is used already or not. if it is not valid, then it is a compulsory miss.
            bool valid = false;
            uint32_t pc = 0;

            // this history is a 2-bit history that is used to predict the outcome of the branch instruction.
            // ideally it would be a uint2_t but that doesn't exist so we use a uint8_t, the smallest data type,
            // and only use the last 2 bits.
            uint8_t history = 0;
        };

        std::vector<Row> table;

        // this should be initialized by bpD from the config file. 
        // it is the default history for a branch instruction that is not in the table or 
        // essentially the baseline assumption for any branch instruction the CPU has never seen before.
        uint8_t defaultHistory;

        // Finds the row for pc. On a miss, installs the default history.
        Row& findRow(uint32_t pc);
    public:
        // rows = Config::bp, defaultState = Config::bpD (0..3)
        BranchPredictor(uint32_t rows, uint32_t defaultState);

        // Called by fetch: returns true if the branch at pc is predicted taken.
        bool predict(uint32_t pc);

        // Called later by execute once the real outcome is known.
        void update(uint32_t pc, bool taken);

        // Shifts the newest outcome (1 = taken, 0 = not taken) into the history.
        static uint8_t shiftInOutcome(uint8_t history, bool taken);

        // Returns true if the history says "taken" (states 0b10 and 0b11).
        static bool predictFromHistory(uint8_t history);
};

#endif