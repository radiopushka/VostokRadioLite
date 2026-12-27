#include "clipper.h"
#include <math.h>
#include <stdio.h>

float run_Clipper(float input, float limit) {

  float rval = input;
  float clipped = rval;
  if (clipped > limit) {
    clipped = limit;
  }
  if (clipped < -limit) {
    clipped = -limit;
  }

  float diff = rval - clipped;
  diff = diff * 0.03;

  // rval = run_FIR(diff, clipped, obj);
  rval = clipped - diff;
  // clip
  rval = tanh(1.5f * (rval / limit)) * (limit);
  if (rval > limit) {
    printf("clip! %f \n", rval);
    rval = limit;
  }
  if (rval < -limit) {
    printf("clip! %f \n", rval);
    rval = -limit;
  }
  return rval;
}
float run_cleanup_Clipper(float input, float limit) {

  float rval = input;
  float clipped = rval;
  if (clipped > limit) {
    clipped = limit;
  }
  if (clipped < -limit) {
    clipped = -limit;
  }

  float diff = rval - clipped;
  diff = diff * 0.03;

  // rval = run_FIR(diff, clipped, obj);
  rval = clipped - diff;
  // clip
  if (rval > limit) {
    printf("clip! %f \n", rval);
    rval = limit;
  }
  if (rval < -limit) {
    printf("clip! %f \n", rval);
    rval = -limit;
  }
  return rval;
}
