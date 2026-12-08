#ifndef MOVELIST
#define MOVELIST
#include "MagicGen.h"

#define MAX_MOVES 256

// The generated moves of one node: a fixed array, one list per ply on the stack.
// scores[i] belongs to moves[i] and is only valid after score_moves.
typedef struct {
    Move moves[MAX_MOVES];
    int scores[MAX_MOVES];
    int count;
} MoveList;

// fills the list with all legal moves, returns the checkers
// (count == 0 means checkmate if the result is not zero, else stalemate)
static inline U64 generate_move_list(const Position* pos, MoveList* list) {
    U64 checkers = 0;
    list->count = magic_generate_moves(pos, &list->moves, &checkers);
    return checkers;
}

// One step of a selection sort: swaps the best scored move of [index, count)
// to index and returns it. Call with index = 0, 1, ... count - 1 in this order.
static inline Move pick_move(MoveList* list, int index) {
    int best = index;
    for (int i = index + 1; i < list->count; i++) {
        if (list->scores[i] > list->scores[best])
            best = i;
    }

    const Move move = list->moves[best];
    const int score = list->scores[best];
    list->moves[best] = list->moves[index];
    list->scores[best] = list->scores[index];
    list->moves[index] = move;
    list->scores[index] = score;
    return move;
}

#endif
