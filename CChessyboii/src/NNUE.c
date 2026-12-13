#include "headers/NNUE.h"

static inline int nnue_feature(int color, int piece, int square) {
	return color * 384 + (piece - pawn) * 64 + square;
}

static inline int oriented(int feature, int perspective) {
	return perspective == white ? feature : (feature < 384 ? feature + 384 : feature - 384) ^ 56;
}

static inline float clipped_relu(float value) {
	if (value < 0)
		return 0;

	if (value > 1)
		return 1;

	return value;
}

void initialize_accumulator(Position* pos, NNUE_ACC* acc, const NNUE_MODEL* net) {
	for (int p = 0; p < PERSPECTIVES; p++) {
		for (int i = 0; i < ACC_SIZE; i++)
			acc->accumulator[p][i] = net->feature_bias[i];
	}

	for (int square = a1; square <= h8; square++) {
		int color = get_color_on_square(pos, square);

		if (color == -1)
			continue;

		int piece = get_piece_on_square(pos, square);

		int feature_index = nnue_feature(color, piece, square);
		for (int p = 0; p < PERSPECTIVES; p++) {
			for (int i = 0; i < ACC_SIZE; i++)
				acc->accumulator[p][i] += net->feature_weights[oriented(feature_index, p)][i];
		}
	}
}

void update_accumulator(NNUE_ACC* acc, const NNUE_MODEL* net, const int* removed_features, int removed_count, const int* added_features, int added_count) {
	for (int p = 0; p < PERSPECTIVES; p++) {
		for (int i = 0; i < removed_count; i++) {
			for (int j = 0; j < ACC_SIZE; j++)
				acc->accumulator[p][j] -= net->feature_weights[oriented(removed_features[i], p)][j];
		}
		for (int i = 0; i < added_count; i++) {
			for (int j = 0; j < ACC_SIZE; j++)
				acc->accumulator[p][j] += net->feature_weights[oriented(added_features[i], p)][j];
		}
	}
}

void nnue_make_move(NNUE_ACC* acc, const NNUE_MODEL* net, const Move move, const Position* pos) {
	int removed_count = 0, added_count = 0;
	int removed_features[2] = { 0 }, added_features[2] = { 0 };

	int from = move_get_from(move);
	int to = move_get_to(move);
	int color = move_get_color(move);
	int piece = move_get_piece(move);
	int promoted = move_get_promoted(move);
	int capture = move_get_capture(move);
	int en_passant = move_get_en_passant(move);
	int castle = move_get_castle(move);
	int captured_piece = get_piece_on_square(pos, to);

	removed_features[removed_count] = nnue_feature(color, piece, from);
	removed_count++;

	if (capture) {
		if (en_passant)
			removed_features[removed_count] = nnue_feature(!color, pawn, color ? to + 8 : to - 8);
		else
			removed_features[removed_count] = nnue_feature(!color, captured_piece, to);
		removed_count++;
	} 
	else if (castle) {
		if (to == g1 || to == g8) {
			removed_features[removed_count] = nnue_feature(color, rook, to + 1); // rook from 
			added_features[added_count] = nnue_feature(color, rook, to - 1); // rook to
		}
		else {
			removed_features[removed_count] = nnue_feature(color, rook, to - 2); // rook from
			added_features[added_count] = nnue_feature(color, rook, to + 1); // rook to
		}
		removed_count++;
		added_count++;
	}

	if (!promoted)
		added_features[added_count] = nnue_feature(color, piece, to);
	else
		added_features[added_count] = nnue_feature(color, promoted, to);
	added_count++;

	update_accumulator(acc, net, removed_features, removed_count, added_features, added_count);
}

float forward_pass(const NNUE_ACC* acc, const NNUE_MODEL* net, int color_to_move) {
	float activated[NNUE_INPUT_SIZE];
	float hidden[HIDDEN_SIZE];

	for (int i = 0; i < ACC_SIZE; i++) {
		activated[i] = clipped_relu(acc->accumulator[color_to_move][i]);
		activated[i + ACC_SIZE] = clipped_relu(acc->accumulator[!color_to_move][i]);
	}

	for (int i = 0; i < HIDDEN_SIZE; i++) {

		float sum = net->hidden_bias[i];

		for (int j = 0; j < NNUE_INPUT_SIZE; j++)
			sum += activated[j] * net->hidden_weights[i][j];

		hidden[i] = clipped_relu(sum);
	}

	float output = net->output_bias;

	for (int i = 0; i < HIDDEN_SIZE; i++)
		output += hidden[i] * net->output_weights[i];

	return output;
}
