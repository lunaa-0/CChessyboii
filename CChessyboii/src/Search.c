#include "headers/Search.h"

static OrderTables tables; // call clear_order_tables(&tables) before the first search

int search(const Position* pos, int depth, int ply, int alpha, int beta) {
    if (depth == 0)
        return evaluate(pos);

    MoveList list;
    U64 checkers = generate_move_list(pos, &list);
    if (list.count == 0)
        return checkers ? -30000 + ply : 0; // mate or stalemate

    score_moves(&list, pos, &tables, ply, NO_MOVE); // hash move goes here later

    for (int i = 0; i < list.count; i++) {
        Move move = pick_move(&list, i);
        Position next = *pos;
        make_move(&next, move);
        int score = -search(&next, depth - 1, ply + 1, -beta, -alpha);

        if (score >= beta) {
            update_order_tables(&tables, &list, i, ply, depth);
            return beta;
        }
        if (score > alpha)
            alpha = score;
    }
    return alpha;
}