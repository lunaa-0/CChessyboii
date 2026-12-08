#ifndef MOVEORDER
#define MOVEORDER
#include "MoveList.h"

/*
 * Move ordering, best first
 *
 *   1. hash move (or PV move)
 *   2. captures and queen promotions, by MVV-LVA
 *   3. first killer move
 *   4. second killer move
 *   5. other quiet moves, by history heuristic
 *   6. under promotions
 */

// from == to == a1 is never a legal move
#define NO_MOVE 0
#define MAX_PLY 128
#define MAX_HISTORY 16384

// quiet moves score in [-MAX_HISTORY, MAX_HISTORY]
enum enumMoveScore {
    SCORE_HASH = 2000000,
    SCORE_TACTICAL = 1000000, // plus MVV-LVA
    SCORE_KILLER_FIRST = 900000,
    SCORE_KILLER_SECOND = 800000,
    SCORE_UNDER_PROMOTION = -1000000
};

// what the search learns about quiet moves, one instance per search thread
typedef struct {
    Move killers[MAX_PLY][2]; // [ply][slot]
    int history[2][64][64];   // [color][from][to]
} OrderTables;

// call before the first search and on a new game
void clear_order_tables(OrderTables* tables);

// assigns a score to every move, hash_move may be NO_MOVE
void score_moves(MoveList* list, const Position* pos, const OrderTables* tables,
                 int ply, Move hash_move);

// call on a beta cutoff, index is the one passed to pick_move for the cutoff move
void update_order_tables(OrderTables* tables, const MoveList* list, int index,
                         int ply, int depth);

#endif
