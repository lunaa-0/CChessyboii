#ifndef PERFT
#define PERFT
#include "MagicGen.h"

// number of leaf nodes at the given depth
unsigned long long perft(const Position* pos, int depth);
// perft with the node count printed per root move, for debugging
unsigned long long perft_divide(const Position* pos, int depth);

#endif
