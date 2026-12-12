#include "temp.h"

double c_to_f(double c) {
    return c * 9.0 / 5.0 + 32.0;
}

const char *weather(double c) {
    if (c < 0)
        return "freezing";
    if (c < 15)
        return "cold";
    if (c < 25)
        return "warm";
    return "hot";
}

double c_to_k(double c) {
    if (c < -273.15)
        return 0;
    return c + 273.15;
}
