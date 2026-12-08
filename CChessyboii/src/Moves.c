#include "headers/Moves.h"

enum update_castle {
	castle_black = 3, castle_black_q = 7, castle_black_k = 11,
	castle_white = 12, castle_white_q = 13, castle_white_k = 14,
	castle_keep = 15
};

// castling rights that survive when a piece leaves or arrives on this square
static int castle_mask(int square) {
	switch (square) {
	case a1: return castle_white_q;
	case e1: return castle_white;
	case h1: return castle_white_k;
	case a8: return castle_black_q;
	case e8: return castle_black;
	case h8: return castle_black_k;
	default: return castle_keep;
	}
}

// first make the nnue move before this one!
void make_move(Position* pos, Move move) {
	int from = move_get_from(move);
	int to = move_get_to(move);
	int color = move_get_color(move);
	int piece = move_get_piece(move);
	int promoted = move_get_promoted(move);
	int capture = move_get_capture(move);
	int en_passant = move_get_en_passant(move);
	int double_push = move_get_double(move);
	int castle = move_get_castle(move);

	// remove the piece from where it moved from (this happens on every type of move)
	pop_bit(&pos->piece_bb[piece], from);
	pop_bit(&pos->piece_bb[color], from);

	// remove the captured piece from its square
	if (capture) {
		int captured_piece = get_piece_on_square(pos, to);
		if (captured_piece != -1) {
			pop_bit(&pos->piece_bb[captured_piece], to);
			pop_bit(&pos->piece_bb[!color], to);
		}
	}

	// on en passants remove the pawn behind instead
	if (en_passant) {
		pop_bit(&pos->piece_bb[pawn], color ? (to + 8) : (to - 8));
		pop_bit(&pos->piece_bb[!color], color ? (to + 8) : (to - 8));
	}

	// set the new position of the piece/promoted piece
	if (!promoted)
		set_bit(&pos->piece_bb[piece], to);
	else
		set_bit(&pos->piece_bb[promoted], to);
	set_bit(&pos->piece_bb[color], to);

	// set the en passant square to the square behind the double pushed pawn if an enemy pawn stands next to it
	// (the move generator checks whether the capture is actually legal)
	pos->en_passant_sq = no_sq;
	if (double_push) {
		if (((to == a4 || to == a5) ? 0 : get_bit(pieces(pos, !color, pawn), to - 1)) ||  // to == a4 || to == a5 and to == h4 || to == h5 serve to prevent wrap arounds
			((to == h4 || to == h5) ? 0 : get_bit(pieces(pos, !color, pawn), to + 1))) {
			pos->en_passant_sq = color ? (to + 8) : (to - 8);
		}
	}

	// move the rook after castling
	if (castle) {
		if (to == g1 || to == g8) {
			pop_bit(&pos->piece_bb[rook], to + 1);
			pop_bit(&pos->piece_bb[color], to + 1);
			set_bit(&pos->piece_bb[rook], to - 1);
			set_bit(&pos->piece_bb[color], to - 1);
		}
		else {
			pop_bit(&pos->piece_bb[rook], to - 2);
			pop_bit(&pos->piece_bb[color], to - 2);
			set_bit(&pos->piece_bb[rook], to + 1);
			set_bit(&pos->piece_bb[color], to + 1);
		}
	}

	// update castling rights: covers king moves, rook moves and rook captures
	pos->castle_right &= castle_mask(from) & castle_mask(to);

	pos->half_move_clock++;
	if (capture || en_passant || piece == pawn)
		pos->half_move_clock = 0;
	pos->color_to_move = !color;
}