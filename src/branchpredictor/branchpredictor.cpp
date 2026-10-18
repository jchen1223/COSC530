#include "branchpredictor.hpp"

// only care about the bottom 2 bits, so we use 0b11u to mask the defaultState to 
// make sure we only keep the last 2 bits of the defaultState.
// then store it in the samllest data type, which is a uint8_t, to save space.
BranchPredictor::BranchPredictor(uint32_t rows, uint32_t defaultState) : table(rows), defaultHistory(static_cast<uint8_t>(defaultState & 0b11u)) {
    // also should be known that table(rows) is a vector of Row structs, 
    // so this will initialize the table with the number of rows each with the default row struct.
}

// this function will return the row or if there isn't an existing row for the branch predictor, then it makes one.
BranchPredictor::Row& BranchPredictor::findRow(uint32_t pc) {
    // pc is the memory address of where the branch instruction lives ]
    // we also need to shift the pc to the right by 2 bits because 
    // each instruction are 4 bytes apart. the idea is that we want to populate the table in sequential order
    // so this means row 0 is populated, the row 1, then row 2, etc. however, if we didn't have the shift.
    // then the first couple of branch instructions would collide as they always go to the same row.
    Row& row = table[(pc >> 2) % table.size()];
    if (!row.valid || row.pc != pc) {
        // Compulsory miss: put the default prediction in the table.
        row.valid = true;
        row.pc = pc;
        row.history = defaultHistory;
    }
    return row;
}

bool BranchPredictor::predict(uint32_t pc) {
    if (table.empty()) {
        // -bp 0: prediction disabled
        return false;                 
    }
    Row& row = findRow(pc);
    return predictFromHistory(row.history);
}

void BranchPredictor::update(uint32_t pc, bool taken) {
    // taken = true or 1 if the branch was taken, false or 0 if it was not taken.
    if (table.empty()) {
        return;                 
    }
    Row& row = findRow(pc);
    row.history = shiftInOutcome(row.history, taken);
    return;
}

// this function is called every time a branch instruction is executed regardless 
// of whether it predicts right or wrong (aka it has to update the history of the branch predictor).
// this function takes the current 2 bit history and the outcome of the branch (taken or not taken)
// and shifts the outcome into the history.
uint8_t BranchPredictor::shiftInOutcome(uint8_t history, bool taken) {
    // so we need to shift the history left by 1 and then OR it with the outcome of the branch (1 for taken, 0 for not taken).
    // the or is needed so whatever the outcome of the branch is, it will be shifted into the history.
    // then we need to mask the result with 0b11 to make sure we only keep the last 2 bits of the history.
    return static_cast<uint8_t>(((history << 1) | static_cast<unsigned>(taken)) & 0b11u);
}

// a 2 bit predictor takes the most significant bit of the 2 bit history to determine if the branch is taken or not.
// if the most significant bit is 1, then the branch is taken. if it is 0, then the branch is not taken.
// so this function takes the 2 bit history and returns true if the branch is taken and false if it is not taken.
bool BranchPredictor::predictFromHistory(uint8_t history) {
    // we first grab the most significant bit of the 2 bit history by shifting it right by 1 and then masking it with 1.
    // this will get us either a 0 or 1, so that'll let us know if we need to take it or not.
    return static_cast<bool>((history >> 1) & 1u);
}