/*
 * Legal move generation with fancy magic bitboards
 * https://chessprogramming.org/Magic_Bitboards
 *
 * Little endian rank-file mapping (a1 = 0, h8 = 63). The magic factors are
 * searched at startup with a fixed random seed, so every run finds the same ones.
 */
#include "headers/MagicGen.h"
#include "headers/BitScan.h"
#include <stdlib.h>

#define NOT_A_FILE 0xFEFEFEFEFEFEFEFEULL
#define NOT_H_FILE 0x7F7F7F7F7F7F7F7FULL
#define RANK_3     0x0000000000FF0000ULL
#define RANK_6     0x0000FF0000000000ULL

#define SQUARE_BB(sq) (1ULL << (sq))

#define ROOK_TABLE_SIZE   102400
#define BISHOP_TABLE_SIZE 5248

// tables

typedef struct {
    U64 mask;     // squares whose occupancy matters
    U64 factor;   // the magic number
    U64* attacks; // this square's part of the shared table
    int shift;
} Magic;

static Magic rook_magics[64];
static Magic bishop_magics[64];
static U64 rook_table[ROOK_TABLE_SIZE];
static U64 bishop_table[BISHOP_TABLE_SIZE];

static U64 knight_table[64];
static U64 king_table[64];
static U64 pawn_table[2][64]; // squares attacked by a pawn of a color
static U64 between[64][64];   // squares strictly between two aligned squares
static U64 line[64][64];      // the whole line through two aligned squares

static const int rook_steps[4][2]   = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
static const int bishop_steps[4][2] = { { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };

static inline U64 magic_attacks(const Magic* m, U64 occ) {
    return m->attacks[((occ & m->mask) * m->factor) >> m->shift];
}

static inline U64 rook_attacks(int sq, U64 occ) {
    return magic_attacks(&rook_magics[sq], occ);
}

static inline U64 bishop_attacks(int sq, U64 occ) {
    return magic_attacks(&bishop_magics[sq], occ);
}

// initialization

// ray by ray reference, only used to fill the tables
static U64 slow_attacks(int sq, U64 occ, const int steps[4][2]) {
    U64 result = 0;
    for (int i = 0; i < 4; i++) {
        int rank = sq / 8 + steps[i][0];
        int file = sq % 8 + steps[i][1];
        while (rank >= 0 && rank < 8 && file >= 0 && file < 8) {
            U64 bit = SQUARE_BB(8 * rank + file);
            result |= bit;
            if (occ & bit)
                break;
            rank += steps[i][0];
            file += steps[i][1];
        }
    }
    return result;
}

static U64 random_u64(U64* state) { // xorshift
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return *state;
}

static void init_magics(Magic* magics, U64* table, const int steps[4][2]) {
    static U64 occupancies[4096], references[4096];
    static int used[4096]; // attempt which last wrote an index
    U64 seed = 0x9E3779B97F4A7C15ULL;
    int attempt = 0;

    for (int i = 0; i < 4096; i++)
        used[i] = 0;

    for (int sq = 0; sq < 64; sq++) {
        Magic* m = &magics[sq];

        // blockers on the far edge of a ray never change the attacks
        U64 rank_bb = 0xFFULL << (8 * (sq / 8));
        U64 file_bb = 0x0101010101010101ULL << (sq % 8);
        U64 edges = (0xFF000000000000FFULL & ~rank_bb) | (0x8181818181818181ULL & ~file_bb);
        m->mask = slow_attacks(sq, 0, steps) & ~edges;

        int bits = 0;
        for (U64 b = m->mask; b; b &= b - 1)
            bits++;
        m->shift = 64 - bits;
        m->attacks = table;

        // every subset of the mask (carry rippler)
        int size = 0;
        U64 subset = 0;
        do {
            occupancies[size] = subset;
            references[size] = slow_attacks(sq, subset, steps);
            size++;
            subset = (subset - m->mask) & m->mask;
        } while (subset);

        // try sparse random factors until no two different attack sets collide
        int i = 0;
        while (i < size) {
            m->factor = random_u64(&seed);
            m->factor &= random_u64(&seed);
            m->factor &= random_u64(&seed);
            attempt++;
            for (i = 0; i < size; i++) {
                int index = (int)((occupancies[i] * m->factor) >> m->shift);
                if (used[index] != attempt) {
                    used[index] = attempt;
                    table[index] = references[i];
                }
                else if (table[index] != references[i])
                    break;
            }
        }
        table += size;
    }
}

void magic_init(void) {
    init_magics(rook_magics, rook_table, rook_steps);
    init_magics(bishop_magics, bishop_table, bishop_steps);

    for (int from = 0; from < 64; from++) {
        knight_table[from] = king_table[from] = 0;
        pawn_table[white][from] = pawn_table[black][from] = 0;

        for (int to = 0; to < 64; to++) {
            int ranks = to / 8 - from / 8;
            int files = abs(to % 8 - from % 8);
            int distance = abs(ranks);
            U64 bit = SQUARE_BB(to);

            if ((distance == 1 && files == 2) || (distance == 2 && files == 1))
                knight_table[from] |= bit;
            if (distance <= 1 && files <= 1 && from != to)
                king_table[from] |= bit;
            if (files == 1 && ranks == 1)
                pawn_table[white][from] |= bit;
            if (files == 1 && ranks == -1)
                pawn_table[black][from] |= bit;

            between[from][to] = line[from][to] = 0;
            for (int piece = 0; piece < 2; piece++) {
                const int (*steps)[2] = piece ? bishop_steps : rook_steps;
                if (slow_attacks(from, 0, steps) & bit) {
                    line[from][to] = (slow_attacks(from, 0, steps) & slow_attacks(to, 0, steps))
                                   | SQUARE_BB(from) | bit;
                    between[from][to] = slow_attacks(from, bit, steps)
                                      & slow_attacks(to, SQUARE_BB(from), steps);
                }
            }
        }
    }
}

// generation

// pieces of color "them" which attack a square, given an occupancy
static inline U64 attackers_to(const Position* pos, int sq, U64 occ, int them) {
    const U64* bb = pos->piece_bb;
    return ((rook_attacks(sq, occ) & (bb[rook] | bb[queen]))
          | (bishop_attacks(sq, occ) & (bb[bishop] | bb[queen]))
          | (knight_table[sq] & bb[knight])
          | (king_table[sq] & bb[king])
          | (pawn_table[!them][sq] & bb[pawn])) & bb[them];
}

static inline int is_square_attacked(const Position* pos, int sq, U64 occ, int them) {
    const U64* bb = pos->piece_bb;
    const U64 enemy = bb[them];

    if (pawn_table[!them][sq] & bb[pawn] & enemy)
        return 1;

    if (knight_table[sq] & bb[knight] & enemy)
        return 1;

    if (king_table[sq] & bb[king] & enemy)
        return 1;

    if (rook_attacks(sq, occ) & (bb[rook] | bb[queen]) & enemy)
        return 1;

    if (bishop_attacks(sq, occ) & (bb[bishop] | bb[queen]) & enemy)
        return 1;

    return 0;
}

// moves of one knight, bishop, rook, queen or king to a set of targets
static inline Move* add_moves(Move* out, int from, U64 targets, int us, int piece, U64 enemy) {
    for (; targets; targets &= targets - 1) {
        int to = lsb(targets);
        *out++ = encode_move(from, to, us, piece, 0, get_bit(enemy, to), 0, 0, 0);
    }
    return out;
}

// a pawn push or capture, expanded to four moves on the last rank
static inline Move* add_pawn_move(Move* out, int from, int to, int us, int capture) {
    if (to >= a8 || to <= h1) {
        for (int promoted = queen; promoted >= knight; promoted--)
            *out++ = encode_move(from, to, us, pawn, promoted, capture, 0, 0, 0);
    }
    else
        *out++ = encode_move(from, to, us, pawn, 0, capture, 0, 0, 0);
    return out;
}

int magic_generate_moves(const Position* pos, Move* list, U64* checkers) {
    const U64* bb = pos->piece_bb;
    const int us = pos->color_to_move;
    const int them = !us;
    const U64 own = bb[us];
    const U64 enemy = bb[them];
    const U64 occ = own | enemy;
    const U64 empty = ~occ;
    const U64 king_bb = own & bb[king];
    const int king_sq = lsb(king_bb);
    Move* out = list;

    *checkers = attackers_to(pos, king_sq, occ, them);

    // king moves, our king must not block enemy sliders
    for (U64 targets = king_table[king_sq] & ~own; targets; targets &= targets - 1) {
        int to = lsb(targets);
        if (!is_square_attacked(pos, to, occ ^ king_bb, them))
            *out++ = encode_move(king_sq, to, us, king, 0, get_bit(enemy, to), 0, 0, 0);
    }

    // in double check only the king can move
    if (*checkers & (*checkers - 1))
        return (int)(out - list);

    // in check the other pieces have to capture or block the checker
    U64 target_mask = ~own;
    if (*checkers)
        target_mask &= *checkers | between[king_sq][lsb(*checkers)];

    // pinned: the only piece between our king and an enemy slider
    U64 pinned = 0;
    U64 pinners = ((rook_attacks(king_sq, 0) & (bb[rook] | bb[queen]))
                 | (bishop_attacks(king_sq, 0) & (bb[bishop] | bb[queen]))) & enemy;
    for (; pinners; pinners &= pinners - 1) {
        U64 blockers = between[king_sq][lsb(pinners)] & occ;
        if (blockers && !(blockers & (blockers - 1)))
            pinned |= blockers & own;
    }

    // knights, a pinned knight can never move
    for (U64 from_bb = own & bb[knight] & ~pinned; from_bb; from_bb &= from_bb - 1) {
        int from = lsb(from_bb);
        out = add_moves(out, from, knight_table[from] & target_mask, us, knight, enemy);
    }

    // sliders, pinned ones stay on the line through the king
    for (int piece = bishop; piece <= queen; piece++) {
        for (U64 from_bb = own & bb[piece]; from_bb; from_bb &= from_bb - 1) {
            int from = lsb(from_bb);
            U64 targets = 0;
            if (piece != rook)
                targets |= bishop_attacks(from, occ);
            if (piece != bishop)
                targets |= rook_attacks(from, occ);
            targets &= target_mask;
            if (get_bit(pinned, from))
                targets &= line[king_sq][from];
            out = add_moves(out, from, targets, us, piece, enemy);
        }
    }

    // unpinned pawns set-wise
    const U64 pawns = own & bb[pawn];
    const U64 free_pawns = pawns & ~pinned;
    const int up = us == white ? 8 : -8;
    const int up_west = up - 1;
    const int up_east = up + 1;
    U64 single, twice, west, east;

    if (us == white) {
        single = (free_pawns << 8) & empty;
        twice = ((single & RANK_3) << 8) & empty & target_mask;
        west = ((free_pawns & NOT_A_FILE) << 7) & enemy & target_mask;
        east = ((free_pawns & NOT_H_FILE) << 9) & enemy & target_mask;
    }
    else {
        single = (free_pawns >> 8) & empty;
        twice = ((single & RANK_6) >> 8) & empty & target_mask;
        west = ((free_pawns & NOT_A_FILE) >> 9) & enemy & target_mask;
        east = ((free_pawns & NOT_H_FILE) >> 7) & enemy & target_mask;
    }
    single &= target_mask;

    for (; single; single &= single - 1) {
        int to = lsb(single);
        out = add_pawn_move(out, to - up, to, us, 0);
    }
    for (; twice; twice &= twice - 1) {
        int to = lsb(twice);
        *out++ = encode_move(to - 2 * up, to, us, pawn, 0, 0, 0, 1, 0);
    }
    for (; west; west &= west - 1) {
        int to = lsb(west);
        out = add_pawn_move(out, to - up_west, to, us, 1);
    }
    for (; east; east &= east - 1) {
        int to = lsb(east);
        out = add_pawn_move(out, to - up_east, to, us, 1);
    }

    // pinned pawns one by one
    for (U64 from_bb = pawns & pinned; from_bb; from_bb &= from_bb - 1) {
        int from = lsb(from_bb);
        U64 pin_line = line[king_sq][from] & target_mask;
        U64 one = (us == white ? SQUARE_BB(from) << 8 : SQUARE_BB(from) >> 8) & empty;
        U64 two = (us == white ? (one & RANK_3) << 8 : (one & RANK_6) >> 8) & empty;

        if (two & pin_line)
            *out++ = encode_move(from, from + 2 * up, us, pawn, 0, 0, 0, 1, 0);

        U64 targets = (one | (pawn_table[us][from] & enemy)) & pin_line;
        for (; targets; targets &= targets - 1) {
            int to = lsb(targets);
            out = add_pawn_move(out, from, to, us, get_bit(enemy, to));
        }
    }

    // en passant: look from our king at the board as it would be after the capture
    const int ep = pos->en_passant_sq;
    if (ep >= a1 && ep < no_sq && ep / 8 == (us == white ? 5 : 2)) {
        const int captured = ep - up;
        if (get_bit(enemy & bb[pawn], captured) && !get_bit(occ, ep)) {
            for (U64 from_bb = pawn_table[them][ep] & pawns; from_bb; from_bb &= from_bb - 1) {
                int from = lsb(from_bb);
                U64 after = (occ ^ SQUARE_BB(from) ^ SQUARE_BB(captured)) | SQUARE_BB(ep);
                if (!(attackers_to(pos, king_sq, after, them) & ~SQUARE_BB(captured)))
                    *out++ = encode_move(from, ep, us, pawn, 0, 1, 1, 0, 0);
            }
        }
    }

    // castling
    const int base = us == white ? 0 : 56; // shifts rank 1 squares to rank 8
    if (!*checkers && king_sq == e1 + base) {
        const U64 rooks = own & bb[rook];

        if ((pos->castle_right & (us == white ? white_short : black_short))
            && get_bit(rooks, h1 + base)
            && !(occ & ((SQUARE_BB(f1) | SQUARE_BB(g1)) << base))
            && !is_square_attacked(pos, f1 + base, occ, them)
            && !is_square_attacked(pos, g1 + base, occ, them))
            *out++ = encode_move(king_sq, g1 + base, us, king, 0, 0, 0, 0, 1);

        if ((pos->castle_right & (us == white ? white_long : black_long))
            && get_bit(rooks, a1 + base)
            && !(occ & ((SQUARE_BB(b1) | SQUARE_BB(c1) | SQUARE_BB(d1)) << base))
            && !is_square_attacked(pos, d1 + base, occ, them)
            && !is_square_attacked(pos, c1 + base, occ, them))
            *out++ = encode_move(king_sq, c1 + base, us, king, 0, 0, 0, 0, 1);
    }

    return (int)(out - list);
}
