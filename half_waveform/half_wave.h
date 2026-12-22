//simple HalfCos limiter
#ifndef HalfCos_LIM
#define HalfCos_LIM

struct HalfCos{
  int buff_size;
  float* ring_buffer;
  float* out_buffer;
  int l_index;
  int o_index;
};

struct HalfCos* init_HalfCos(int size);
float run_HalfCos(struct HalfCos* obj,float input,float limit,float pre_limit);
float run_HalfCos_delay(struct HalfCos* obj,float input);
void free_HalfCos(struct HalfCos* obj);

#endif // !HalfCos_LIM
