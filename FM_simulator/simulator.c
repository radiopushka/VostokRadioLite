#include "simulator.h"
#include <stdlib.h>

struct FM_MPX *FM_MPX_decode_init(int rate) {

  struct FM_MPX *mpx = malloc(sizeof(struct FM_MPX));

  mpx->lpf_diff = LP_init(15000.0f, 10.0f, rate);
  mpx->lpf_sum = LP_init(15000.0f, 10.0f, rate);

  mpx->lpf_l = LP_init(8000.0f, 0.5f, rate);
  mpx->lpf_r = LP_init(8000.0f, 0.5f, rate);
  return mpx;
}

void FM_MPX_decode(struct FM_MPX *mpx, float in, float s38khz, int *L, int *R) {

  struct LP *mono = mpx->lpf_sum;
  struct LP *hf = mpx->lpf_diff;

  float lpr = LP_process(mono, in);
  float lmr = LP_process(hf, in * s38khz);

  float l = lpr + lmr;
  float r = lpr - lmr;

  *L = LP_process(mpx->lpf_l, l);
  *R = LP_process(mpx->lpf_r, r);
}
void FM_MPX_decode_free(struct FM_MPX *mpx) {

  free(mpx->lpf_diff);
  free(mpx->lpf_sum);
  free(mpx);
}
