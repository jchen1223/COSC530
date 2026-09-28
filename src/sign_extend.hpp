#ifndef SIGN_EXTEND_HPP
#define SIGN_EXTEND_HPP

#include <cstdint>

// inline keyword allows us to put the function defintinion in the header instead of a .cpp file. 
// if we didn't then the compiler would think we have redefined function and throw an error.

// sign extend function meant for negative numbers to perserve their values.
inline uint32_t signExtend(uint32_t value, uint32_t signBitPos) {
    // so our signMask is 0x0 should start as all zeroes.
    // we add a 1 to it so the zeroth bit becomes 1 so our signmask is really 0x00000001 
    // or 0000 ... 0000 0000 0001
    // then we shift it by the position of the sign bit in the original value.
    uint32_t signMask = 1u << signBitPos;

    // then we take our signMask and subtract it by 1.
    // this way all the bits before the sign bit position bit is now 1 
    // and the sign bit position bit is now 0 instead of it being 1.
    // then we do a signMask | with the (signMask - 1u) to make it so that all the bits are now 1's.
    // so in other words, low mask sign bit position bit is 1 now instead of 0 and all preceding bits are also 1.

    // for the bit arithmetic or bit subtraction part of signMask - 1u, the bit that cannot perform the subtraction
    // will have to borrow from its neighbor and when it does then the bit is updated to 1 and the carry bit is also updated to 1.
    // then we take that carry bit and pass it down which is how we get something like every bit before the sign bit is 1 and the sign bit is 0.
    uint32_t lowMask = signMask | (signMask - 1u);

    // then we flip the bits
    // this essentially sign extends it.
    uint32_t highMask = ~lowMask;

    // so the lowmask is the range where the bits that our values live reside
    // the high mask is the range further beyond so where we need to sign extend, so the area where we need to fill with 0s or 1s.

    // the value being right shifted by the signBitPos makes it so that the sign bit is now on the zeroth bit or index or position.
    // then we AND it with 1 to get either a 1 or 0. this will tell us whether it is negative or positive.
    // so if it is 0 then the original value is positive and 1 if the original value is negative.
    // so then we do 0u - ((value >> signBitPos) & 1u), this part basically performs underflow or does nothing
    // this instruction underflows when it is a negative number and thus it performs 0u - 1.
    // when the cpu performs borrow, it updates the bit that is borrowing from 0 to 1, along with the carry/borrow bit
    // however, it doesn't actually check if it can so it percolate or domino effects up all the way till the last bit where 
    // it cannot borrow anymore and drops off the carry/borrow bit to the cpu. the cpu knows the context of it being a carry or borrow bit.
    uint32_t sign = 0u - ((value >> signBitPos) & 1u);

    // here we do the value AND lowMask to make sure all the value bits including the sign bit survive
    // this way if there is junk inside the value then it handles that too.
    // then we do the same with sign AND highMask to also provide sanitization.
    // then we OR the two together to get the sign extended version of the value.
    return (value & lowMask) | (sign & highMask);
}

#endif