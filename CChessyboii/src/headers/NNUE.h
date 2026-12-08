#ifndef NNUE
#define NNUE
#include <stdint.h>
#include "Position.h"
#include "headers/Moves.h"

#define INPUTS 768
#define ACC_SIZE 256
#define HIDDEN_SIZE 32


typedef struct {
    float feature_weights[INPUTS][ACC_SIZE];
    float feature_bias[ACC_SIZE];

    float hidden_weights[HIDDEN_SIZE][ACC_SIZE];
    float hidden_bias[HIDDEN_SIZE];

    float output_weights[HIDDEN_SIZE];
    float output_bias;
} NNUE_MODEL;

typedef struct {
    float accumulator[ACC_SIZE];
} NNUE_ACC;

void initialize_accumulator(Position *pos, NNUE_ACC *acc, const NNUE_MODEL *net);

void update_accumulator(NNUE_ACC* acc, const NNUE_MODEL* net, const int* removed_features, int removed_count, const int* added_features, int added_count);

// this nnue_make_move HAS to be done before making the actual move on the board!!!
void nnue_make_move(NNUE_ACC* acc, const NNUE_MODEL* net, const Move move, const Position* pos);

float forward_pass(const NNUE_ACC* acc, const NNUE_MODEL* net);

static inline float clipped_relu(float value) {
	if (value < 0)
		return 0;

	if (value > 1)
		return 1;

	return value;
}

#endif