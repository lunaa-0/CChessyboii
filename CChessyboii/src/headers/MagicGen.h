#ifndef MAGICGEN
#define MAGICGEN
#include "Position.h"
#include "Moves.h"

#define MAX_MOVES 256

// builds the attack tables, call once at program start before generating moves
void magic_init(void);

// all legal moves of the side to move,
// list must hold MAX_MOVES entries and the position needs exactly one king per side
int magic_generate_moves(const Position* pos, Move* list, U64* checkers);

#endif
