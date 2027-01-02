
#include <math.h>
#include <stdint.h>
#include <string.h>

enum State { IDLE, NEXT_PS, NEXT_RT_SEG };
enum State STATE = IDLE;
uint32_t BIT_INDEX = 0;
int SIGN = 1;
uint32_t data = 0;

enum Ramp { RIDLE, RAMP_UP, RAMP_DOWN };
enum Ramp RSTATE = RIDLE;
// waveform pointers for transition generation
float *ramp_start;
float *ramp_end;
float *ramp_index = 0;
// prev_val and c_val are two samples from a sine wave at the data rate
// they are from the same waveform used for transition generation

// RDS frame
int block_index = 0;
int rt_index = 0;
uint16_t block_codes[] = {0x0FC, 0x198, 0x168, 0x1b4};
uint32_t pre_gen_ps[16];
uint32_t pre_gen_rt[64];
uint32_t p_bit=0UL;

int AB_bit=0;

int rt_enabled = 0;
int rt_size = 64;

float signal_RDS = 1.0f;

uint32_t create_RDS_word(uint16_t code, uint16_t data) {
  uint32_t reg = ((uint32_t)data) << 10;
  for (int i = 25; i >= 10; i--) {
    if (reg & (1UL << i)) {
      reg ^= ((uint32_t)0x5B9 << (i - 10));
    }
  }
  uint32_t checkword = (reg ^ code) & 0x3FF;
  return (((uint32_t)data) << 10) | checkword;
}

float rds_encoder_fsm(float prev_val, float c_val, int *data_ready) {

  int trigger = (prev_val < 0.0f && c_val >= 0.0f);
  int trigger_half = (c_val <= 0.0f && prev_val > 0.0f);

  int PREV_SIGN = SIGN;

  enum State NEXT_STATE = STATE;
  switch (STATE) {
  case IDLE:
      NEXT_STATE = NEXT_PS;
      BIT_INDEX = 0;
      // 16 bit packet, 10 bit block code
      data = pre_gen_ps[0];
      block_index = 1;
    break;
  case NEXT_PS:
    if (trigger_half) {
      SIGN = -SIGN;
    }
    if (trigger) {
      //if (bit) // phase reversal if zero
      uint32_t bit = (data >> (25 - BIT_INDEX)) & 1UL;
      p_bit=bit ^ p_bit;
      if (p_bit) // phase reversal if zero
        SIGN = 1;
      else
        SIGN = -1;

      BIT_INDEX++;
      if (BIT_INDEX >= 26) {
        BIT_INDEX = 0;
        data = pre_gen_ps[block_index];

        block_index++;
        if (block_index >= 16) {
          block_index = 0;
          if (rt_enabled){
            NEXT_STATE = NEXT_RT_SEG;
            }
        }
      }
    }

    break;
  case NEXT_RT_SEG:
    if (trigger_half) {
      SIGN = -SIGN;
    }
    if (trigger) {
      uint32_t bit = (data >> (25 - BIT_INDEX)) & 1UL;
      p_bit=bit ^ p_bit;
      if (p_bit) // phase reversal if zero
        SIGN = 1;
      else
        SIGN = -1;
      BIT_INDEX++;
      if (BIT_INDEX >= 26) {
        BIT_INDEX = 0;
        int full_index = rt_index + block_index;
        data = pre_gen_rt[full_index];


        block_index++;
        if (block_index >= 16) { 

            block_index = 0;
            NEXT_STATE = NEXT_PS;
            rt_index += 16;
            if(rt_index >= rt_size){
              rt_index=0;
            }
         }
        
      }
    }

    break;
  }

  *data_ready=(rt_index==0 && STATE != NEXT_RT_SEG);
  //
  STATE = NEXT_STATE;

  // if SIGN goes from positive to negative, initiate waveform generator sine
  // ramp from +1.0f to -1.0f;
  //
  // if SIGN goes from negative to positive, initiate
  // waveform generator sine ramp from -1.0f to +1.0f;
  int trigger_LH = (PREV_SIGN == -1 && SIGN == 1);
  int trigger_HL = (PREV_SIGN == 1 && SIGN == -1);

  if (trigger_LH) {
    ramp_index = ramp_start;
    RSTATE = RAMP_UP;
  }
  if (trigger_HL) {
    ramp_index = ramp_start;
    RSTATE = RAMP_DOWN;
  }

  enum Ramp RNEXT_STATE = RSTATE;

  switch (RSTATE) {
  case RIDLE:
    break;
  case RAMP_UP:
    signal_RDS = (*ramp_index);
    ramp_index++;
    if (ramp_index >= ramp_end) {

      RNEXT_STATE = RIDLE;
    }
    break;
  case RAMP_DOWN:
    signal_RDS = -(*ramp_index);
    ramp_index++;
    if (ramp_index >= ramp_end) {
      RNEXT_STATE = RIDLE;
    }
    break;
  }
  RSTATE = RNEXT_STATE;
  return signal_RDS;
}

float rds_setup_ramp(float *wave, int bsize) {
  int ramp = 0;
  float init_peak;
  float error = 1.0f;
  float *ramp_start_pre;
  for (int i = 1; i < bsize - 1; i++) {
    float prev = wave[i - 1];
    float cur = wave[i];
    float next = wave[i + 1];
    // negative to positive ramp
    if ((ramp == 0) && cur < prev && cur < next) {
      ramp_start_pre = wave + i;
      init_peak = cur;
      ramp = 1;
    }

    if ((ramp == 1) && cur > prev && cur > next) {
      // peak error should be  -0.000115
      float terror = fabsf(init_peak + cur);
      if (terror < error) {
        error = terror;
        ramp_start = ramp_start_pre;
        ramp_end = wave + i;
      }
      ramp = 0;
    }
  }
  ramp_index = ramp_start;
  return error;
}

// TP is 1 bit, PI_code 16 bits, PTY 5 bits, MS 1 bit
// PS must be 8 chars
// DI is 1 for stereo, 0 for mono
// AF alternate frequencies if 2x8bit
void set_RDS_ps(uint16_t PI_code, uint16_t AF, int TP, int PTY, int MS, int DI,
                char *PS) {
  int pre_ittr = 0;
  for (int i = 0; i < 4; i++) {
    uint16_t block_b = ((uint16_t)*(PS)) << 8 | ((uint16_t)*(PS + 1));
    PS = PS + 2;
    for (int bl = 0; bl < 4; bl++) {
      uint16_t data = 0;
      uint16_t cur_DI = 0;
      if (i == 0)
        cur_DI = DI & 1;
      if (i == 2)
        cur_DI = 1;
      switch (bl) {
      case 0:
        data = PI_code;
        break;
      case 1:
        data = ((uint16_t)(TP & 1) << 10) | ((uint16_t)(PTY & 31) << 5) |
               ((uint16_t)(MS & 1) << 3) | (cur_DI << 2) | i;
        break;
      case 2:
        data = AF;
        break;
      case 3:
        data = block_b;
        break;
      }
      pre_gen_ps[pre_ittr] = create_RDS_word(block_codes[bl], data);
      pre_ittr++;
    }
  }
}
void set_RDS_rt(uint16_t PI_code, uint16_t AF, int TP, int PTY,
                char *RT) {
  char t_RT[64];
  int len=strlen(RT);
  for(int i=0;i<64;i++){
    if(i>=len){
      t_RT[i]=0x0D;
    }else{
      t_RT[i]=RT[i];
    }
  }
  RT=t_RT;
  rt_enabled=1;
  int pre_ittr = 0;
  for (int i = 0; i < 16; i++) {
    uint16_t block_1 = ((uint16_t)*(RT)) << 8 | ((uint16_t)*(RT + 1));
    RT = RT + 2;
    uint16_t block_2 = ((uint16_t)*(RT)) << 8 | ((uint16_t)*(RT + 1));
    RT = RT + 2;
    for (int bl = 0; bl < 4; bl++) {
      uint16_t data = 0;
      switch (bl) {
      case 0:
        data = PI_code;
        break;
      case 1:
        data = (2 << 12) | ((uint16_t)(TP & 1) << 10) | ((uint16_t)(PTY & 31) << 5) |
               ((uint16_t)(AB_bit & 1) << 4) | i;
        break;
      case 2:
        data = block_1;
        break;
      case 3:
        data = block_2;
        break;
      }
      pre_gen_rt[pre_ittr] = create_RDS_word(block_codes[bl], data);
      pre_ittr++;
    }
  }
  AB_bit=~AB_bit;
}
