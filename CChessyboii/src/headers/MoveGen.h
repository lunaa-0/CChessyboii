#ifndef MOVEGEN
#define MOVEGEN
#include "Bitboards.h"
#include "Position.h"
#include "Moves.h"

// no legal chess position has more than 218 moves
#define MAX_MOVES 256

enum Direction {
    NORTH,
    SOUTH,
    EAST,
    WEST,

    NORTH_EAST,
    NORTH_WEST,
    SOUTH_EAST,
    SOUTH_WEST,

    KNIGHT_NNE,
    KNIGHT_NNW,
    KNIGHT_ENE,
    KNIGHT_ESE,
    KNIGHT_SSE,
    KNIGHT_SSW,
    KNIGHT_WSW,
    KNIGHT_WNW
};

// square index difference (to - from) of one step, indexed by enum Direction
static const int directionOffset[16] = {
     8,  -8,   1,  -1,
     9,   7,  -7,  -9,
    17,  15,  10,  -6,
   -15, -17, -10,   6
};

// DirGolem result: all strictly legal moves as one target set per direction
typedef struct {
    U64 targets[16]; // indexed by enum Direction
    U64 attacked;    // squares attacked by the opponent (sliders see through our king)
    U64 checkers;    // opponent pieces giving check
    U64 pinned;      // our absolutely pinned pieces
} MoveTargets;

// generates the target sets for the side to move, the position needs exactly one king per side
void generate_move_targets(const Position* pos, MoveTargets* mt);

// turns the target sets into a move list, returns the number of moves
int serialize_moves(const Position* pos, const MoveTargets* mt, Move* list);

// both steps in one call, list must hold MAX_MOVES entries
int generate_moves(const Position* pos, Move* list);

// zero together with checkers != 0 means checkmate, with checkers == 0 stalemate
static inline U64 any_move_target(const MoveTargets* mt) {
    U64 all = 0;
    for (int dir = 0; dir < 16; dir++)
        all |= mt->targets[dir];
    return all;
}

#endif