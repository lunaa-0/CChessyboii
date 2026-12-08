#include "headers/Perft.h"
#include <stdio.h>

unsigned long long perft(const Position* pos, int depth) {
    if (depth == 0)
        return 1;

    Move list[MAX_MOVES];
    U64 checkers;
    int count = magic_generate_moves(pos, list, &checkers);
    if (depth == 1)
        return (unsigned long long)count; // bulk counting

    unsigned long long nodes = 0;
    for (int i = 0; i < count; i++) {
        Position next = *pos; // copy-make
        make_move(&next, list[i]);
        nodes += perft(&next, depth - 1);
    }
    return nodes;
}

unsigned long long perft_divide(const Position* pos, int depth) {
    if (depth < 1)
        return 1;

    Move list[MAX_MOVES];
    U64 checkers;
    int count = magic_generate_moves(pos, list, &checkers);
    unsigned long long total = 0;

    for (int i = 0; i < count; i++) {
        Position next = *pos;
        make_move(&next, list[i]);
        unsigned long long nodes = perft(&next, depth - 1);

        int from = move_get_from(list[i]);
        int to = move_get_to(list[i]);
        int promoted = move_get_promoted(list[i]);
        printf("%c%c%c%c", 'a' + from % 8, '1' + from / 8, 'a' + to % 8, '1' + to / 8);
        if (promoted)
            printf("%c", piece_to_char[promoted]);
        printf(": %llu\n", nodes);
        total += nodes;
    }
    printf("\nTotal: %llu\n", total);
    return total;
}