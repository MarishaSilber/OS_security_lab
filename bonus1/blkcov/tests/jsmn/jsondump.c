#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jsmn.h"

static const char *type_name(jsmntype_t t)
{
    switch (t) {
    case JSMN_OBJECT:    return "object";
    case JSMN_ARRAY:     return "array";
    case JSMN_STRING:    return "string";
    case JSMN_PRIMITIVE: return "primitive";
    default:             return "undefined";
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s file.json\n", argv[0]);
        return 2;
    }

    FILE *f = fopen(argv[1], "r");
    if (!f) {
        perror(argv[1]);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) {
        fclose(f);
        return 1;
    }

    char *buf = malloc((size_t)n + 1);
    if (!buf) {
        fclose(f);
        return 1;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return 1;
    }
    buf[n] = 0;
    fclose(f);

    jsmn_parser p;
    jsmntok_t tok[256];
    jsmn_init(&p);
    int r = jsmn_parse(&p, buf, (size_t)n, tok, 256);
    if (r < 0) {
        printf("parse error %d\n", r);
        free(buf);
        return 1;
    }

    int objects = 0, arrays = 0, strings = 0, primitives = 0;
    for (int i = 0; i < r; i++) {
        switch (tok[i].type) {
        case JSMN_OBJECT:    objects++;    break;
        case JSMN_ARRAY:     arrays++;     break;
        case JSMN_STRING:    strings++;    break;
        case JSMN_PRIMITIVE: primitives++; break;
        default: break;
        }
    }

    printf("tokens=%d objects=%d arrays=%d strings=%d primitives=%d\n",
           r, objects, arrays, strings, primitives);
    if (r > 0)
        printf("root=%s\n", type_name(tok[0].type));

    free(buf);
    return 0;
}