#include "headers/NNUE.h"

void initialize_accumulator(Position* pos, NNUE_ACC* acc, const NNUE_MODEL* net) {
	for (int i = 0; i < ACC_SIZE; i++) 
		acc->accumulator[i] = net->feature_bias[i];

	for (int square = a1; square <= h8; square++) {
		int color = get_color_on_square(pos, square);
		if (color == -1)
			continue;
		int type = get_piece_on_square(pos, square) - pawn;

		int feature_index = color * 384 + type * 64 + square;

		for (int i = 0; i < ACC_SIZE; i++)
			acc->accumulator[i] += net->feature_weights[feature_index][i];
	}
}

void update_accumulator(NNUE_ACC* acc, const NNUE_MODEL* net, const int* removed_features, int removed_count, const int* added_features, int added_count) {
	for (int i = 0; i < removed_count; i++) {
		for (int j = 0; j < ACC_SIZE; j++)
			acc->accumulator[j] -= net->feature_weights[removed_features[i]][j];
	}
	for (int i = 0; i < added_count; i++) {
		for (int j = 0; j < ACC_SIZE; j++)
			acc->accumulator[j] += net->feature_weights[added_features[i]][j];
	}
}

void nnue_make_move(NNUE_ACC* acc, const NNUE_MODEL* net, const Move move, const Position* pos) {
	int removed_count = 0, added_count = 0;
	int removed_features[2] = { 0 }, added_features[2] = { 0 };

	int from = move_get_from(move);
	int to = move_get_to(move);
	int color = move_get_color(move);
	int type = move_get_piece(move) - pawn;
	int promoted = move_get_promoted(move);
	int capture = move_get_capture(move);
	int en_passant = move_get_en_passant(move);
	int castle = move_get_castle(move);
	int captured_type = get_piece_on_square(pos, to) - pawn;

	removed_features[removed_count] = color * 384 + type * 64 + from;
	removed_count++;

	if (capture) {
		if (en_passant)
			removed_features[removed_count] = !color * 384 + pawn * 64 + pos->en_passant_sq;
		else
			removed_features[removed_count] = !color * 384 + captured_type * 64 + to;
		removed_count++;
	} 
	else if (castle) {
		if (to == g1 || to == g8) {
			removed_features[removed_count] = color * 384 + rook * 64 + to + 1; // rook from
			added_features[added_count] = color * 384 + rook * 64 + to - 1; // rook to
		}
		else {
			removed_features[removed_count] = color * 384 + rook * 64 + to - 2; // rook from
			added_features[added_count] = color * 384 + rook * 64 + to + 1; // rook to
		}
		removed_count++;
		added_count++;
	}

	if (!promoted)
		added_features[added_count] = color * 384 + type * 64 + to;
	else
		added_features[added_count] = color * 384 + promoted * 64 + to;

	update_accumulator(acc, net, removed_features, removed_count, added_features, added_count);
}

float forward_pass(const NNUE_ACC* acc, const NNUE_MODEL* net) {
	float activated[ACC_SIZE];
	float hidden[HIDDEN_SIZE];

	for (int j = 0; j < ACC_SIZE; j++)
		activated[j] = clipped_relu(acc->accumulator[j]);

	for (int i = 0; i < HIDDEN_SIZE; i++) {

		float sum = net->hidden_bias[i];

		for (int j = 0; j < ACC_SIZE; j++)
			sum += activated[j] * net->hidden_weights[i][j];

		hidden[i] = clipped_relu(sum);
	}

	float output = net->output_bias;

	for (int i = 0; i < HIDDEN_SIZE; i++)
		output += hidden[i] * net->output_weights[i];

	return output;
}
