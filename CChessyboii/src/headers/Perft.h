#ifndef PERFT
#define PERFT
#include "MoveGen.h"

// a legal move generator: generate_moves (DirGolem) or magic_generate_moves
typedef int (*Generator)(const Position* pos, Move* list);

// number of leaf nodes at the given depth
unsigned long long perft(Generator generate, const Position* pos, int depth);
// perft with the node count printed per root move, for debugging
unsigned long long perft_divide(Generator generate, const Position* pos, int depth);

#endif
