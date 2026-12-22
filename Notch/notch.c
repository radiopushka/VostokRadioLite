#include "notch.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

struct Notch *Notch_init(float center, float bandwidth, float srate) {
    struct Notch *n = calloc(1, sizeof(*n));
    if (!n) return NULL;

    double w0    = 2.0 * M_PI * (double)center / (double)srate;
    double Q     = (double)center / (double)bandwidth;
    double alpha = sin(w0) / (2.0 * Q);
    double cosw  = cos(w0);
    double a0    = 1.0 + alpha;

    n->b0 =  1.0 / a0;
    n->b1 = -2.0 * cosw / a0;
    n->b2 =  1.0 / a0;
    n->a1 = -2.0 * cosw / a0;
    n->a2 = (1.0 - alpha) / a0;
    n->s1 = n->s2 = 0.0;
    return n;
}

float do_Notch(struct Notch *n, float input) {
    double x = (double)input;
    double y = n->b0 * x + n->s1;
    n->s1 = n->b1 * x - n->a1 * y + n->s2;
    n->s2 = n->b2 * x - n->a2 * y;
    return (float)y;
}
