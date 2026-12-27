#ifndef SIMULATOR
#define SIMULATOR
#include "../Notch/notch.h"

struct FM_MPX {

  struct LP *lpf_sum;
  struct LP *lpf_l;
  struct LP *lpf_r;
  struct LP *lpf_diff;
};

void FM_MPX_decode(struct FM_MPX *mpx, float in, float s38khz, int *L, int *R);
struct FM_MPX *FM_MPX_decode_init(int rate);
void FM_MPX_decode_free(struct FM_MPX *mpx);

#endif // !SIMULATOR
