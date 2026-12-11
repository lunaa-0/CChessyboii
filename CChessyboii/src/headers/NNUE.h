#ifndef NNUE
#define NNUE
#include <stdint.h>
#include "Position.h"
#include "headers/Moves.h"

#define INPUTS 768
#define ACC_SIZE 256
#define HIDDEN_SIZE 32

#define PERSPECTIVES 2
#define NNUE_INPUT_SIZE (ACC_SIZE * PERSPECTIVES)

typedef struct {
    float feature_weights[PERSPECTIVES][INPUTS][ACC_SIZE];
    float feature_bias[PERSPECTIVES][ACC_SIZE];

    float hidden_weights[HIDDEN_SIZE][NNUE_INPUT_SIZE];
    float hidden_bias[HIDDEN_SIZE];

    float output_weights[HIDDEN_SIZE];
    float output_bias;
} NNUE_MODEL;

typedef struct {
    float accumulator[PERSPECTIVES][ACC_SIZE];
} NNUE_ACC;

void initialize_accumulator(Position *pos, NNUE_ACC *acc, const NNUE_MODEL *net);

void update_accumulator(NNUE_ACC* acc, const NNUE_MODEL* net, const int* removed_features, int removed_count, const int* added_features, int added_count);

// this nnue_make_move HAS to be done before making the actual move on the board!!!
void nnue_make_move(NNUE_ACC* acc, const NNUE_MODEL* net, const Move move, const Position* pos);

float forward_pass(const NNUE_ACC* acc, const NNUE_MODEL* net, int color_to_move);

#endif