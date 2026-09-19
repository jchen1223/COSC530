#ifndef SIGN_EXTEND_HPP
#define SIGN_EXTEND_HPP

#include <cstdint>

// inline keyword allows us to put the function defintinion in the header instead of a .cpp file. 
// if we didn't then the compiler would think we have redefined function and throw an error.

// the reason as to why having multiple redefintions of the same function is bad is because when the linker turns it into a object file
// for example like, main.o, then it will be turned into binary machine code which are just 0's and 1's. 
// so if we have multiple definitions of the same function then the linker will not know which one to use and will throw an error.
// the obj file, despite the source code being identical, could be slightly different in 0's and 1's due to the location of the function in memory. 
// so the linker will not know which one to use and will throw an error.
// in other words, multiple redefinitions of the same function have the same name tag and thus the compiler 
// wouldn't know which one you are referring to and they are slighly different despite the same source code.

// sign extend function meant for negative numbers to perserve their values.
inline uint32_t signExtend(uint32_t value, uint32_t signBitPos) {
    // we use 31 instead of 32 because we have to account for the 0 index of the bits. therefore 31 is the 32nd bit position.
    // grab the number of bits to shift the sign bit to the 31st bit position.
    uint32_t shift = 31 - signBitPos;

    // first thing to do is shift the value so that the sign bit position is at the 31st bit position.
    // then we cast it to a signed integer so that it changes the >> operator from logical shift to arithmetic shift.
    // now if we were to right shift then it would introduce 1's in the left most bits if the sign bit was 1. 
    // If the sign bit was 0 then it would introduce 0's in the left most bits. so then we shift it back to its original position 
    // and cast it back to an unsigned integer. this way we can preserve the value of the negative number.

    // arithmetic shifting only happens when the data type that is being shifted is signed. it does not care about the signedness of the shift.
    // the compiler checks the data type of the variable and if it is signed then it will do an arithmetic shift. 
    // if it is unsigned then it will do a logical shift.
    // arithmetic left shift is functionally identical to a logical left shift because zeros are always shifted in from the right. 
    
    return static_cast<uint32_t>((static_cast<int32_t>(value << shift)) >> shift);
}

#endif