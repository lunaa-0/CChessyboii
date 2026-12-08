#include "headers/MoveOrder.h"
#include <stdlib.h>
#include <string.h>

// neither capture nor promotion
static int is_quiet(Move move) {
    return !move_get_capture(move) && !move_get_promoted(move);
}

/* MVV-LVA, for captures and queen promotions
 *
 * enum enumPiece is already ordered pawn < knight < bishop < rook < queen < king,
 * so it serves as the piece value. The factor 8 makes the victim always count
 * more than the aggressor. A queen promotion counts like an extra queen victim.
 */
static int mvv_lva(const Position* pos, Move move) {
    int victim = 0;
    if (move_get_en_passant(move))
        victim = pawn; // the target square is empty
    else if (move_get_capture(move))
        victim = get_piece_on_square(pos, move_get_to(move));

    if (move_get_promoted(move) == queen)
        victim += queen;

    return 8 * victim - (int)move_get_piece(move);
}

static int score_move(const Position* pos, const OrderTables* tables, Move move, int ply, Move hash_move) {
    if (move == hash_move)
        return SCORE_HASH;

    const int promoted = move_get_promoted(move);
    if (promoted && promoted != queen)
        return SCORE_UNDER_PROMOTION;

    if (!is_quiet(move))
        return SCORE_TACTICAL + mvv_lva(pos, move);

    if (ply < MAX_PLY) {
        if (move == tables->killers[ply][0])
            return SCORE_KILLER_FIRST;
        if (move == tables->killers[ply][1])
            return SCORE_KILLER_SECOND;
    }

    return tables->history[move_get_color(move)][move_get_from(move)][move_get_to(move)];
}

void clear_order_tables(OrderTables* tables) {
    memset(tables, 0, sizeof(*tables));
}

void score_moves(MoveList* list, const Position* pos, const OrderTables* tables, int ply, Move hash_move) {
    for (int i = 0; i < list->count; i++)
        list->scores[i] = score_move(pos, tables, list->moves[i], ply, hash_move);
}

/* history gravity
 * Keeps every entry in [-MAX_HISTORY, MAX_HISTORY], so no aging is needed to
 * prevent overflows. bonus must be in the same range.
 */
static void add_history(OrderTables* tables, Move move, int bonus) {
    int* entry = &tables->history[move_get_color(move)][move_get_from(move)][move_get_to(move)];
    *entry += bonus - *entry * abs(bonus) / MAX_HISTORY;
}

void update_order_tables(OrderTables* tables, const MoveList* list, int index, int ply, int depth) {
    const Move cutoff = list->moves[index];
    if (!is_quiet(cutoff))
        return; // MVV-LVA already orders these

    // newest killer first, both slots stay different
    if (ply < MAX_PLY && tables->killers[ply][0] != cutoff) {
        tables->killers[ply][1] = tables->killers[ply][0];
        tables->killers[ply][0] = cutoff;
    }

    int bonus = depth * depth;
    if (bonus > MAX_HISTORY)
        bonus = MAX_HISTORY;

    add_history(tables, cutoff, bonus);

    // pick_move left the moves searched before in front of index, they failed to cut
    for (int i = 0; i < index; i++) {
        if (is_quiet(list->moves[i]))
            add_history(tables, list->moves[i], -bonus);
    }
}
