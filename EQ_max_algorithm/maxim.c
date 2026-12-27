#include "maxim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void adjust_eq(float *eq, float *fft_out, int bins, float *restrict limit,
               float *restrict release, float *restrict attack) {
  float *restrict release_ittr = release;
  float *restrict attack_ittr = attack;

  float *restrict fft_out_ittr = fft_out;
  float *restrict limit_l = limit;
  for (float *restrict eq_ittr = eq; eq_ittr < eq + bins;
       eq_ittr++, fft_out_ittr++) {
    if (*fft_out_ittr != 0) {
      float next = *eq_ittr;
      float amplitude = *fft_out_ittr;
      float current = amplitude * next;
      float target = *limit_l;

      if (target < current) {

        next = next * (*attack_ittr);
        if (next < 0.0f)
          next = 0.0f;
      } else if (target > current) {

        next = next * (1.0f + *release_ittr);
        if (next > 1.0)
          next = 1.0;
      }
      *eq_ittr = next;
      release_ittr++;
      attack_ittr++;
      limit_l++;
    }
  }
}
// gain controller
// set to 100 for Pi zero, set to 1024 for normal computers
int agc_lookahead = 5;
struct Gain_Control *gain_control_init(float attack, float release,
                                       float target, float noise_th) {
  struct Gain_Control *gc = malloc(sizeof(struct Gain_Control));
  gc->attack = attack;
  gc->release = release;
  gc->target = target;
  gc->RMS_sum = malloc(sizeof(float) * agc_lookahead);
  memset(gc->RMS_sum, 0, sizeof(float) * agc_lookahead);
  gc->gain = 1.0;
  gc->noise_th = noise_th;
  return gc;
}
void set_gain_control(struct Gain_Control *gc, float target, float attack,
                      float release, float noise_th) {
  gc->attack = attack;
  gc->release = release;
  gc->target = target;
  gc->noise_th = noise_th;
}

void gain_control(struct Gain_Control *gc, float levo, float pravo) {
  float target = gc->target;
  float attack = gc->attack;
  float release = gc->release;
  float left = levo;
  float right = pravo;
  float stereo = left - right;
  float sum = (fabsf((left + right)) + fabsf(stereo));

  /*float run_sum = 0;
  for(float* restrict i = gc->RMS_sum + (agc_lookahead-1);i>gc->RMS_sum;i--){
      float val = *(i-1);
      run_sum = run_sum + val;
      *i = val;
  }
  run_sum = run_sum + sum;
  *(gc->RMS_sum) = sum;

  */

  float rms_val = sum * gc->gain;

  if (rms_val > target) {
    // float gain_delta = (gc->gain - target / (rms_val));
    gc->gain = gc->gain * attack;
    if (gc->gain < 0.0f)
      gc->gain = 0.0f;
  } else if (rms_val < target) {

    if (sum < gc->noise_th) {
      float divider = (sum / gc->noise_th) * release;
      gc->gain = gc->gain * (1.0f + divider);
      if (gc->gain > 1000.0f)
        gc->gain = 1000.0f;

    } else {
      gc->gain = gc->gain * (1.0f + release);
      if (gc->gain > 1000.0f)
        gc->gain = 1000.0f;
    }
    // printf("gain: %f\n", gc->gain);
  }
}

void free_gain_control(struct Gain_Control *gc) {
  free(gc->RMS_sum);
  free(gc);
}
