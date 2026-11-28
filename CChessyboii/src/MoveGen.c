/*
 * DirGolem - Direction-wise Generation of Legal Moves, AVX2 version
 * https://chessprogramming.org/DirGolem
 * https://chessprogramming.org/AVX2
 *
 * Algorithm by Gerd Isenberg (after HansDamf's SSE2 code). One 256 bit register
 * holds four directions, filled in parallel with Kogge-Stone and variable shifts.
 * Little endian rank-file mapping (a1 = 0, h8 = 63).
 *
 * Each lane stands for one line through a square. "up" shifts left (towards h8),
 * "down" shifts right (towards a1):
 *
 *   lane  line            up           down
 *    0    vertical        NORTH        SOUTH
 *    1    horizontal      EAST         WEST
 *    2    diagonal        NORTH_EAST   SOUTH_WEST
 *    3    antidiagonal    NORTH_WEST   SOUTH_EAST
 *
 * Compile with /arch:AVX2 (MSVC) or -mavx2 (GCC, Clang).
 */
#include "headers/MoveGen.h"

#ifndef __AVX2__
#error "This MoveGen.c needs AVX2: use /arch:AVX2 (MSVC) or -mavx2 (GCC, Clang)"
#endif

#include <immintrin.h>

#define ALL_SQUARES 0xFFFFFFFFFFFFFFFFULL
#define NOT_A_FILE  0xFEFEFEFEFEFEFEFEULL
#define NOT_H_FILE  0x7F7F7F7F7F7F7F7FULL
#define NOT_AB_FILE 0xFCFCFCFCFCFCFCFCULL
#define NOT_GH_FILE 0x3F3F3F3F3F3F3F3FULL

#define RANK_4 0x00000000FF000000ULL
#define RANK_5 0x000000FF00000000ULL
#define RANK_3 0x0000000000FF0000ULL
#define RANK_6 0x0000FF0000000000ULL

#define SQUARE_BB(sq) (1ULL << (sq))

 /* bit scan
  * Inlined hardware instructions for the serialization. The board must not be empty.
  */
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

// vector helpers

// arguments in lane order 0..3
static inline __m256i lanes(U64 l0, U64 l1, U64 l2, U64 l3) {
    return _mm256_set_epi64x((long long)l3, (long long)l2, (long long)l1, (long long)l0);
}

static inline __m256i broadcast(U64 b) { return _mm256_set1_epi64x((long long)b); }

static inline __m256i and_v(__m256i a, __m256i b) { return _mm256_and_si256(a, b); }
static inline __m256i or_v(__m256i a, __m256i b) { return _mm256_or_si256(a, b); }

// union of all four lanes
static inline U64 union_of_lanes(__m256i v) {
    __m128i x = _mm_or_si128(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1));
    x = _mm_or_si128(x, _mm_unpackhi_epi64(x, x));
    U64 result;
    _mm_storel_epi64((__m128i*) & result, x);
    return result;
}

// one step 

// the same amounts in both directions
static inline __m256i line_shifts(void) { return lanes(8, 1, 9, 7); }

static inline __m256i up_wraps(void) {
    return lanes(ALL_SQUARES, NOT_A_FILE, NOT_A_FILE, NOT_H_FILE);
}
static inline __m256i down_wraps(void) {
    return lanes(ALL_SQUARES, NOT_H_FILE, NOT_H_FILE, NOT_A_FILE);
}

static inline __m256i step_up(__m256i b) {
    return and_v(_mm256_sllv_epi64(b, line_shifts()), up_wraps());
}
static inline __m256i step_down(__m256i b) {
    return and_v(_mm256_srlv_epi64(b, line_shifts()), down_wraps());
}

/* Kogge-Stone attack fills
 * Occluded fill in four directions at once, then one more step, so the result
 * excludes the sliders themselves but includes the first blocker.
 */
static inline __m256i attacks_up(__m256i gen, U64 occ) {
    const __m256i s1 = line_shifts();
    const __m256i s2 = _mm256_add_epi64(s1, s1);
    const __m256i s4 = _mm256_add_epi64(s2, s2);
    __m256i pro = _mm256_andnot_si256(broadcast(occ), up_wraps());

    gen = or_v(gen, and_v(pro, _mm256_sllv_epi64(gen, s1)));
    pro = and_v(pro, _mm256_sllv_epi64(pro, s1));
    gen = or_v(gen, and_v(pro, _mm256_sllv_epi64(gen, s2)));
    pro = and_v(pro, _mm256_sllv_epi64(pro, s2));
    gen = or_v(gen, and_v(pro, _mm256_sllv_epi64(gen, s4)));
    return step_up(gen);
}

static inline __m256i attacks_down(__m256i gen, U64 occ) {
    const __m256i s1 = line_shifts();
    const __m256i s2 = _mm256_add_epi64(s1, s1);
    const __m256i s4 = _mm256_add_epi64(s2, s2);
    __m256i pro = _mm256_andnot_si256(broadcast(occ), down_wraps());

    gen = or_v(gen, and_v(pro, _mm256_srlv_epi64(gen, s1)));
    pro = and_v(pro, _mm256_srlv_epi64(pro, s1));
    gen = or_v(gen, and_v(pro, _mm256_srlv_epi64(gen, s2)));
    pro = and_v(pro, _mm256_srlv_epi64(pro, s2));
    gen = or_v(gen, and_v(pro, _mm256_srlv_epi64(gen, s4)));
    return step_down(gen);
}

/* knight steps 
 * lane      0     1     2     3
 * up       NNE   NNW   ENE   WNW
 * down     SSE   SSW   WSW   ESE
 * Swapping lane 3 gives the order of enum Direction.
 */
static inline __m256i knight_up(__m256i b) {
    return and_v(_mm256_sllv_epi64(b, lanes(17, 15, 10, 6)),
        lanes(NOT_A_FILE, NOT_H_FILE, NOT_AB_FILE, NOT_GH_FILE));
}
static inline __m256i knight_down(__m256i b) {
    return and_v(_mm256_srlv_epi64(b, lanes(15, 17, 10, 6)),
        lanes(NOT_A_FILE, NOT_H_FILE, NOT_GH_FILE, NOT_AB_FILE));
}
static inline __m256i knight_attacks(U64 b) {
    __m256i v = broadcast(b);
    return or_v(knight_up(v), knight_down(v));
}

// squares attacked by pawns of the given color, spread over the diagonal lanes
static inline __m256i pawn_attacks(U64 b, int color) {
    __m256i v = lanes(0, 0, b, b);
    return color == white ? step_up(v) : step_down(v);
}

/* en passant
 * A single square cannot express that one of two capturing pawns
 * is pinned, and FEN strings do not guarantee it, so each capture is verified
 * here by looking from our king at the board as it would be after the capture.
 */
static int en_passant_is_legal(const Position* pos, U64 from, U64 to, U64 captured) {
    int us = pos->color_to_move;
    int them = !us;
    U64 king_bb = pieces(pos, us, king);
    U64 occ = (occupancy(pos) ^ from ^ captured) | to;
    U64 rq = pieces(pos, them, rook) | pieces(pos, them, queen);
    U64 bq = pieces(pos, them, bishop) | pieces(pos, them, queen);

    __m256i king_v = broadcast(king_bb);
    __m256i super = or_v(attacks_up(king_v, occ), attacks_down(king_v, occ));
    __m256i attackers = and_v(super, lanes(rq, rq, bq, bq));
    attackers = or_v(attackers, and_v(knight_attacks(king_bb),
        broadcast(pieces(pos, them, knight))));
    attackers = or_v(attackers, and_v(pawn_attacks(king_bb, us),
        broadcast(pieces(pos, them, pawn) & ~captured)));
    return union_of_lanes(attackers) == 0;
}

static void add_en_passant(const Position* pos, MoveTargets* mt) {
    if (pos->en_passant_sq < a1 || pos->en_passant_sq >= no_sq)
        return;

    int us = pos->color_to_move;
    U64 to = SQUARE_BB(pos->en_passant_sq) & (us == white ? RANK_6 : RANK_3);
    U64 captured = (us == white ? to >> 8 : to << 8) & pieces(pos, !us, pawn);
    if (!captured || (to & occupancy(pos)))
        return;

    U64 pawns = pieces(pos, us, pawn);
    // the two capture directions and the square each capturing pawn would come from
    int dir_a = us == white ? NORTH_EAST : SOUTH_WEST;
    int dir_b = us == white ? NORTH_WEST : SOUTH_EAST;
    U64 from_a = (us == white ? (to >> 9) & NOT_H_FILE : (to << 9) & NOT_A_FILE) & pawns;
    U64 from_b = (us == white ? (to >> 7) & NOT_A_FILE : (to << 7) & NOT_H_FILE) & pawns;

    if (from_a && en_passant_is_legal(pos, from_a, to, captured))
        mt->targets[dir_a] |= to;
    if (from_b && en_passant_is_legal(pos, from_b, to, captured))
        mt->targets[dir_b] |= to;
}

/* castling
 * Shows up as a two square king step EAST or WEST.
 */
static void add_castling(const Position* pos, MoveTargets* mt) {
    int us = pos->color_to_move;
    int base = us == white ? 0 : 56; // shifts rank 1 squares to rank 8
    int short_right = us == white ? white_short : black_short;
    int long_right = us == white ? white_long : black_long;

    if (mt->checkers || !(pieces(pos, us, king) & (SQUARE_BB(e1) << base)))
        return;

    U64 occ = occupancy(pos);
    U64 rooks = pieces(pos, us, rook);

    U64 short_path = (SQUARE_BB(f1) | SQUARE_BB(g1)) << base;
    if ((pos->castle_right & short_right)
        && (rooks & (SQUARE_BB(h1) << base))
        && !((occ | mt->attacked) & short_path))
        mt->targets[EAST] |= SQUARE_BB(g1) << base;

    U64 long_empty = (SQUARE_BB(b1) | SQUARE_BB(c1) | SQUARE_BB(d1)) << base;
    U64 long_safe = (SQUARE_BB(c1) | SQUARE_BB(d1)) << base; // b1/b8 may be attacked
    if ((pos->castle_right & long_right)
        && (rooks & (SQUARE_BB(a1) << base))
        && !(occ & long_empty)
        && !(mt->attacked & long_safe))
        mt->targets[WEST] |= SQUARE_BB(c1) << base;
}

// generation

void generate_move_targets(const Position* pos, MoveTargets* mt) {
    const int us = pos->color_to_move;
    const int them = !us;

    const U64 occ = occupancy(pos);
    const U64 own = occupancy_color(pos, us);
    const U64 enemy = occupancy_color(pos, them);
    const U64 king_bb = pieces(pos, us, king);
    const U64 xray = occ ^ king_bb; // our king does not block enemy sliders

    const U64 their_rq = pieces(pos, them, rook) | pieces(pos, them, queen);
    const U64 their_bq = pieces(pos, them, bishop) | pieces(pos, them, queen);
    const __m256i their_sliders = lanes(their_rq, their_rq, their_bq, their_bq);
    const __m256i king_v = broadcast(king_bb);

    /* ---- phase 1: enemy attacks, pins and checks ---- */

    const __m256i their_up = attacks_up(their_sliders, xray);
    const __m256i their_down = attacks_down(their_sliders, xray);
    const __m256i super_up = attacks_up(king_v, occ);
    const __m256i super_down = attacks_down(king_v, occ);

    // in-between sets, one line through our king per lane: opposite directions meet
    const __m256i inbetween = or_v(and_v(their_up, super_down),
        and_v(their_down, super_up));

    // sliders, knights, king and pawns of the opponent
    const U64 their_king = pieces(pos, them, king);
    __m256i attacked_v = or_v(their_up, their_down);
    attacked_v = or_v(attacked_v, knight_attacks(pieces(pos, them, knight)));
    attacked_v = or_v(attacked_v, step_up(broadcast(their_king)));
    attacked_v = or_v(attacked_v, step_down(broadcast(their_king)));
    attacked_v = or_v(attacked_v, pawn_attacks(pieces(pos, them, pawn), them));
    const U64 attacked = union_of_lanes(attacked_v);

    // in check?

    const U64 all_inbetween = union_of_lanes(inbetween);
    const U64 blocks = all_inbetween & ~occ; // only non empty for a distant check

    __m256i checkers_v = and_v(or_v(super_up, super_down), their_sliders);
    checkers_v = or_v(checkers_v, and_v(knight_attacks(king_bb),
        broadcast(pieces(pos, them, knight))));
    checkers_v = or_v(checkers_v, and_v(pawn_attacks(king_bb, us),
        broadcast(pieces(pos, them, pawn))));
    const U64 checkers = union_of_lanes(checkers_v);

    // universe or empty, without branches
    const U64 null_if_check = 0ULL - (U64)((attacked & king_bb) == 0);
    const U64 null_if_dbl_check = 0ULL - (U64)((checkers & (checkers - 1)) == 0);

    const U64 check_to = checkers | blocks | null_if_check;
    const U64 target_mask = ~own & check_to & null_if_dbl_check;
    const U64 king_mask = ~(own | attacked);

    mt->attacked = attacked;
    mt->checkers = checkers;
    mt->pinned = all_inbetween & own;

    // phase 2: our legal moves

    // per lane the pieces which are not pinned on one of the three other lines
    const __m256i pinned_elsewhere = _mm256_xor_si256(broadcast(all_inbetween), inbetween);

    // sliding pieces
    const U64 our_rq = pieces(pos, us, rook) | pieces(pos, us, queen);
    const U64 our_bq = pieces(pos, us, bishop) | pieces(pos, us, queen);
    const __m256i sliders = _mm256_andnot_si256(pinned_elsewhere,
        lanes(our_rq, our_rq, our_bq, our_bq));
    const __m256i mask_v = broadcast(target_mask);
    __m256i up = and_v(attacks_up(sliders, occ), mask_v);
    __m256i down = and_v(attacks_down(sliders, occ), mask_v);

    // king moves
    const __m256i king_mask_v = broadcast(king_mask);
    up = or_v(up, and_v(step_up(king_v), king_mask_v));
    down = or_v(down, and_v(step_down(king_v), king_mask_v));

    // pawns: pushes in lane 0, captures in lanes 2 and 3
    const U64 pawns = pieces(pos, us, pawn);
    const __m256i free_pawns = _mm256_andnot_si256(pinned_elsewhere,
        lanes(pawns, 0, pawns, pawns));
    const U64 empty = ~occ;
    const U64 double_rank = us == white ? RANK_4 : RANK_5;

    const __m256i one = us == white ? step_up(free_pawns) : step_down(free_pawns);
    const __m256i pushed = and_v(one, lanes(empty, 0, 0, 0));
    const __m256i two = us == white ? step_up(pushed) : step_down(pushed);
    __m256i pawn_moves = or_v(and_v(one, lanes(empty, 0, enemy, enemy)),
        and_v(two, lanes(empty & double_rank, 0, 0, 0)));
    pawn_moves = and_v(pawn_moves, mask_v);

    if (us == white)
        up = or_v(up, pawn_moves);
    else
        down = or_v(down, pawn_moves);

    // reorder the lanes to the order of enum Direction and store
    const __m256i lo = _mm256_unpacklo_epi64(up, down); // N  S  NE SW
    const __m256i hi = _mm256_unpackhi_epi64(up, down); // E  W  NW SE
    const __m256i orthogonal = _mm256_permute2x128_si256(lo, hi, 0x20); // N  S  E  W
    __m256i diagonal = _mm256_permute2x128_si256(lo, hi, 0x31);         // NE SW NW SE
    diagonal = _mm256_permute4x64_epi64(diagonal, _MM_SHUFFLE(1, 3, 2, 0)); // NE NW SE SW
    _mm256_storeu_si256((__m256i*) & mt->targets[NORTH], orthogonal);
    _mm256_storeu_si256((__m256i*) & mt->targets[NORTH_EAST], diagonal);

    // knights, a pinned knight can never move
    const __m256i knights = broadcast(pieces(pos, us, knight) & ~all_inbetween);
    const __m256i k_up = and_v(knight_up(knights), mask_v);
    const __m256i k_down = and_v(knight_down(knights), mask_v);
    // 0xC0 takes lane 3 from the second operand
    _mm256_storeu_si256((__m256i*) & mt->targets[KNIGHT_NNE],
        _mm256_blend_epi32(k_up, k_down, 0xC0)); // NNE NNW ENE ESE
    _mm256_storeu_si256((__m256i*) & mt->targets[KNIGHT_SSE],
        _mm256_blend_epi32(k_down, k_up, 0xC0)); // SSE SSW WSW WNW

    add_en_passant(pos, mt);
    add_castling(pos, mt);
}

/* serialization
 * The source of a target in a sliding direction (which includes king and pawn
 * moves) is the first occupied square among to - step, to - 2 * step, ...
 *
 * source_ray holds these squares for one extreme target square, h8 for positive
 * and a1 for negative steps, and a single shift moves them to any target. Squares
 * which wrap around the board edge lie beyond the real source, so they need no
 * masking: the nearest bit is always the right one.
 */
static const U64 source_ray[8] = { // indexed by enum Direction
    0x0080808080808080ULL, // NORTH       h8 - 8k
    0x0101010101010100ULL, // SOUTH       a1 + 8k
    0x7FFFFFFFFFFFFFFFULL, // EAST        h8 - k
    0xFFFFFFFFFFFFFFFEULL, // WEST        a1 + k
    0x0040201008040201ULL, // NORTH_EAST  h8 - 9k
    0x0102040810204081ULL, // NORTH_WEST  h8 - 7k
    0x8102040810204080ULL, // SOUTH_EAST  a1 + 7k
    0x8040201008040200ULL  // SOUTH_WEST  a1 + 9k
};

// what is needed to turn a source and target square into a move
typedef struct {
    U64 type_bit0, type_bit1, type_bit2; // enum enumPiece of every square, bit by bit
    U64 enemy;
    int us;
    int ep_sq;
} SerialState;

// appends the move (or the four promotions) of a king, pawn or sliding piece
static inline Move* add_line_move(Move* out, const SerialState* s, int from, int to, int dir) {
    const int piece = (int)(((s->type_bit0 >> from) & 1)
        | (((s->type_bit1 >> from) & 1) << 1)
        | (((s->type_bit2 >> from) & 1) << 2));
    const int capture = get_bit(s->enemy, to);

    if (piece == pawn) {
        if (to >= a8 || to <= h1) {
            for (int promoted = queen; promoted >= knight; promoted--)
                *out++ = encode_move(from, to, s->us, pawn, promoted, capture, 0, 0, 0);
        }
        else {
            const int en_passant = (dir >= NORTH_EAST) & (to == s->ep_sq);
            const int double_push = (to - from == 16) | (from - to == 16);
            *out++ = encode_move(from, to, s->us, pawn, 0,
                capture | en_passant, en_passant, double_push, 0);
        }
    }
    else {
        const int castle = (piece == king) & ((to - from == 2) | (from - to == 2));
        *out++ = encode_move(from, to, s->us, piece, 0, capture, 0, 0, castle);
    }
    return out;
}

int serialize_moves(const Position* pos, const MoveTargets* mt, Move* list) {
    const U64* bb = pos->piece_bb;
    const U64 occ = bb[white] | bb[black];

    SerialState s;
    s.type_bit0 = bb[knight] | bb[rook] | bb[king];                // 3, 5, 7
    s.type_bit1 = bb[pawn] | bb[knight] | bb[queen] | bb[king];    // 2, 3, 6, 7
    s.type_bit2 = bb[bishop] | bb[rook] | bb[queen] | bb[king];    // 4, 5, 6, 7
    s.us = pos->color_to_move;
    s.enemy = bb[!s.us];
    s.ep_sq = pos->en_passant_sq;

    Move* out = list;

    for (int dir = NORTH; dir <= SOUTH_WEST; dir++) {
        U64 targets = mt->targets[dir];
        const U64 ray = source_ray[dir];

        if (directionOffset[dir] > 0) { // source below the target
            for (; targets; targets &= targets - 1) {
                const int to = lsb(targets);
                const int from = msb(occ & (ray >> (63 - to)));
                out = add_line_move(out, &s, from, to, dir);
            }
        }
        else { // source above the target
            for (; targets; targets &= targets - 1) {
                const int to = lsb(targets);
                const int from = lsb(occ & (ray << to));
                out = add_line_move(out, &s, from, to, dir);
            }
        }
    }

    for (int dir = KNIGHT_NNE; dir <= KNIGHT_WNW; dir++) {
        const int step = directionOffset[dir];
        for (U64 targets = mt->targets[dir]; targets; targets &= targets - 1) {
            const int to = lsb(targets);
            *out++ = encode_move(to - step, to, s.us, knight, 0, get_bit(s.enemy, to), 0, 0, 0);
        }
    }

    return (int)(out - list);
}

int generate_moves(const Position* pos, Move* list) {
    MoveTargets mt;
    generate_move_targets(pos, &mt);
    return serialize_moves(pos, &mt, list);
}