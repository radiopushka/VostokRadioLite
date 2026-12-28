#include "notch.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct Notch *Notch_init(float center, float bandwidth, float srate) {
  struct Notch *n = calloc(1, sizeof(*n));
  if (!n)
    return NULL;

  float w0 = 2.0 * M_PI * (float)center / (float)srate;
  float Q = (float)center / (float)bandwidth;
  float alpha = sin(w0) / (2.0 * Q);
  float cosw = cos(w0);
  float a0 = 1.0 + alpha;

  n->b0 = 1.0 / a0;
  n->b1 = -2.0 * cosw / a0;
  n->b2 = 1.0 / a0;
  n->a1 = -2.0 * cosw / a0;
  n->a2 = (1.0 - alpha) / a0;
  n->s1 = n->s2 = 0.0;
  return n;
}

float do_Notch(struct Notch *n, float input) {
  float x = (float)input;
  if (x < 1e-25f && x >= 0.0f)
    x = 1e-25f;
  if (x > -1e-25f && x < 0.0f)
    x = -1e-25f;

  float y = n->b0 * x + n->s1;
  n->s1 = n->b1 * x - n->a1 * y + n->s2;
  n->s2 = n->b2 * x - n->a2 * y;
  return (float)y;
}

struct LP *LP_init(float cutoff, float Q, float srate) {
  struct LP *lp = calloc(1, sizeof(*lp));
  float w0 = 2.0 * M_PI * (float)cutoff / (float)srate;
  float cosw = cos(w0);
  float alpha = sin(w0) / (2.0 * Q);
  float a0 = 1.0 + alpha;
  lp->b0 = (1.0 - cosw) * 0.5 / a0;
  lp->b1 = (1.0 - cosw) / a0;
  lp->b2 = (1.0 - cosw) * 0.5 / a0;
  lp->a1 = -2.0 * cosw / a0;
  lp->a2 = (1.0 - alpha) / a0;
  return lp;
}

float LP_process(struct LP *lp, float input) {
  float x = input;
  if (x < 1e-25f && x >= 0.0f)
    x = 1e-25f;
  if (x > -1e-25f && x < 0.0f)
    x = -1e-25f;

  float y = lp->b0 * x + lp->s1;
  lp->s1 = lp->b1 * x - lp->a1 * y + lp->s2;
  lp->s2 = lp->b2 * x - lp->a2 * y;
  return (float)y;
}
