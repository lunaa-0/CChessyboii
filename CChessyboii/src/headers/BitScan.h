#ifndef BITSCAN
#define BITSCAN
#include "Bitboards.h"

// Inlined hardware bit scans for the move generators. The board must not be empty.

#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>

static inline int lsb(U64 b) { // index of the least significant one bit
    unsigned long i;
#ifdef _M_X64
    _BitScanForward64(&i, b);
    return (int)i;
#else
    if (_BitScanForward(&i, (unsigned long)b))
        return (int)i;
    _BitScanForward(&i, (unsigned long)(b >> 32));
    return (int)i + 32;
#endif
}

static inline int msb(U64 b) { // index of the most significant one bit
    unsigned long i;
#ifdef _M_X64
    _BitScanReverse64(&i, b);
    return (int)i;
#else
    if (_BitScanReverse(&i, (unsigned long)(b >> 32)))
        return (int)i + 32;
    _BitScanReverse(&i, (unsigned long)b);
    return (int)i;
#endif
}
#else
static inline int lsb(U64 b) { return __builtin_ctzll(b); }
static inline int msb(U64 b) { return 63 - __builtin_clzll(b); }
#endif

#endif
