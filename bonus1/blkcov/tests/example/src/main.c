#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "conv/temp.h"
#include "text/words.h"

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s temp|text ARG\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "temp") == 0) {
        double c = atof(argv[2]);
        printf("%.1f C = %.1f F, %s\n", c, c_to_f(c), weather(c));
    } else if (strcmp(argv[1], "text") == 0) {
        printf("words=%d vowels=%d\n", count_words(argv[2]), count_vowels(argv[2]));
    } else {
        fprintf(stderr, "unknown command %s\n", argv[1]);
        return 1;
    }
    return 0;
}
