#include "./EQ_max_algorithm/maxim.h"
#include "./FFT/FFT.h"
#include "./FM_simulator/simulator.h"
#include "./Notch/notch.h"
#include "./RDS/RDS.c"
#include "./clipper/clipper.h"
#include "alsa_pipe/alsa_pipe.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// the Raspberry Pi will have no cli control, purely config file based
// CPU is limited
#include "./config_file/config.h"

char recording[32];
char playback[32];

const float int_value = 2147400000.0;
const float nint_value = -2147400000.0;
// rates fixed to 48khz and 192 khz

int decode_mpx = 0;
// is an AM transmitter
int am_transmitter = 0;
float am_cutoff = 5000.0f;

// user settings:
float pilot_amp = 0.09;
float rds_amp = 0.04;
int c1_MPX = 1;
int c2_MPX = 1;
float bass_cut = 80.0f;
// post AGC limiter amp and image spectral limiter
float pre_amp = 0.7;
float post_amp = 1;
float limit_value_head = 2.3e9;
float *l_release;
float *l_attack;
int lookahead = 3;
float mlt_ratio = 0.4;
// the raspberry pi zero can do 9 bins max
// always 45 bins now, mandatory as of 2027
int bins = 45; // valid values: 5,9,15,30,45
// pre limiter equalization
float *pre_eq;
// gain controller
float attack = 0.03;
float release = 0.003;
float target = 6e9; // 3e9 for pi zero and 6e9 for normal setups
float noise_th = 2e6;

// high pass filter
float alpha = (400.0) / 48000.0;
float nalpha; // 10hz
float hpv_l = 0;
float hpv_r = 0;

// baseband high pass filter
float baseband_hpf = 0;
int baseband_hpf_en = 0;
float baseband_alpha = 0;

// AGC response curve, roll off around 300Hz
const float agc_alpha = 300.0 / 48000.0;
float nagc_alpha = 1.0 - agc_alpha;
float bhpv_l = 0;
float bhpv_r = 0;
float bass_boost = 0.4;
float nbass_boost;

// DC removal
float DC_l = 0;
float DC_r = 0;
float aDC = 0.0000001;
float naDC = 1.0 - 0.0000001;

// RDS PS options
int PI_code=0x7049;
int AF = 0xE0;
int TP = 0;
int PTY = 9;
int MS = 1;
int DI = 1;
char PS[] = {' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
char active_RT[64];

// 38khz limit

// AGC response
// float agc_hpf=0.001;
// float nagc_hpf=1-agc_hpf;
//
//
// simple stokemask
float prev_comp = 0.0;
float stmultiplier = 1.0;

// sampling mask
float samp_mask[] = {0.1667f, 0.3333f, 0.3333f, 0.1667f};
int mask_index = 0;
float samp_mask_s[] = {0.0f, 0.0f, 0.0f, 0.0f};
float samp_mask_m[] = {0.0f, 0.0f, 0.0f, 0.0f};

// anti aliasing for composite signals
int mpx_anti_alias = 1;
int composite_alg = 0;
double cv_frame[] = {0.1, 0.8, 0.1};

float composite_release = 0.0001;
int composite_lookahead = 10;
// sample rate tunning
int discard_samples = 0;
// so that we can call this later from a gui
void pre_set_settings() {
  nalpha = 1 - alpha;
  nbass_boost = 1 - bass_boost;
}
void setup_globals_from_config(char *file) {
  CfgRaster cfg = read_cfg_file(file);
  if (!cfg) {
    printf("config file not found\n");
    return;
  }
  // RDS
  char *PI_code_f = get_value_by(cfg, "RDS", "picode");
  if (PI_code_f) {
    PI_code = strtol(PI_code_f,NULL, 16);

    printf("[RDS] PI code:%d\n", PI_code);
  }
  char *AF_f = get_value_by(cfg, "RDS", "AF");
  if (AF_f) {
    AF = atoi(AF_f);

    printf("[RDS] AF:%d\n", AF);
  }
  char *PTY_f = get_value_by(cfg, "RDS", "PTY");
  if (PTY_f) {
    PTY = atoi(PTY_f);

    printf("[RDS] PTY:%d\n", PTY);
  }
  char *MS_f = get_value_by(cfg, "RDS", "MS");
  if (MS_f) {
    MS = atoi(MS_f);

    printf("[RDS] MS:%d\n", MS);
  }
  char *DI_f = get_value_by(cfg, "RDS", "DI");
  if (DI_f) {
    DI = atoi(DI_f);

    printf("[RDS] DI(stereo):%d\n", DI);
  }
  char *PS_f = get_value_by(cfg, "RDS", "PS");
  if (PS_f) {
    int st_size = strlen(PS_f);
    int itr = 8;
    if (st_size < itr)
      itr = st_size;
    for (int i = 0; i < itr; i++) {
      PS[i] = PS_f[i];
    }

    printf("[RDS] PS: %c%c%c%c%c%c%c%c\n", PS[0], PS[1], PS[2], PS[3], PS[4],
           PS[5], PS[6], PS[7]);
  }
  char *RT_f = get_value_by(cfg, "RDS", "Static_RT");
  if (RT_f) {
    snprintf(active_RT,64,"%s",RT_f);

  }


  // audio playback recording
  char *recording_f = get_value_by(cfg, "audio", "iface");
  char *playback_f = get_value_by(cfg, "audio", "oface");
  if (recording_f)
    sprintf(recording, "%s", recording_f);
  if (playback_f)
    sprintf(playback, "%s", playback_f);
  printf("read config\n");
  printf("playback: %s, rec: %s\n", playback, recording);

  // clock tunning
  char *sample_f = get_value_by(cfg, "audio", "discard_samples");
  if (sample_f) {
    discard_samples = atoi(sample_f) * 2;
    printf("sample discard: %d\n", discard_samples / 2);
  }
  char *decode_f = get_value_by(cfg, "audio", "decode_MPX");
  if (decode_f) {
    decode_mpx = atoi(decode_f);
    printf("MPX decoding\n");
  }
  char *am_f = get_value_by(cfg, "audio", "am_transmitter");
  if (am_f) {
    am_transmitter = atoi(am_f);
    printf("AM transmitter\n");
  }

  // MPX settings
  char *pilot_amp_f = get_value_by(cfg, "MPX", "pilot_amp");
  if (pilot_amp_f) {
    pilot_amp = atof(pilot_amp_f);
    printf("pilot amp: %f\n", pilot_amp);
  }
  char *rds_amp_f = get_value_by(cfg, "MPX", "rds_amp");
  if (rds_amp_f) {
    rds_amp = atof(rds_amp_f);
    printf("rds amp: %f\n", rds_amp);
  }

  char *c1_mpx_f = get_value_by(cfg, "MPX", "c1_mpx");
  if (c1_mpx_f) {
    c1_MPX = atof(c1_mpx_f);
    printf("channel 1 MPX: %d\n", c1_MPX);
  }
  char *c2_mpx_f = get_value_by(cfg, "MPX", "c2_mpx");
  if (c2_mpx_f) {
    c2_MPX = atof(c2_mpx_f);
    printf("channel 1 MPX: %d\n", c2_MPX);
  }

  char *baseband_hpf_en_f = get_value_by(cfg, "MPX", "baseband_hpf_en");
  if (baseband_hpf_en_f) {
    baseband_hpf_en = atoi(baseband_hpf_en_f);

    printf("baseband_highpass\n");
  }
  char *amlpf_f = get_value_by(cfg, "MPX", "am_cutoff");
  if (amlpf_f) {
    am_cutoff = atoi(amlpf_f);

    printf("am transmitter cutoff: %f\n", am_cutoff);
  }

  char *baseband_hpf_en_freq = get_value_by(cfg, "MPX", "baseband_hpf_freq");
  if (baseband_hpf_en_freq) {
    float bs_f = atof(baseband_hpf_en_freq);
    baseband_alpha = bs_f / 192000.0;
  }

  // limiter
  char *pre_amp_f = get_value_by(cfg, "limiter", "pre_amp");
  if (pre_amp_f) {
    pre_amp = atof(pre_amp_f);
    printf("pre amp: %f\n", pre_amp);
  }
  char *bass_cut_f = get_value_by(cfg, "limiter", "basscut");
  if (bass_cut_f) {
    bass_cut = atof(bass_cut_f);
    printf("pre limiter bass cut(Hz): %f\n", bass_cut);
  }

  char *lookahead_f = get_value_by(cfg, "limiter", "lookahead");
  if (lookahead_f) {
    lookahead = atoi(lookahead_f);
    printf("lookahead: %d\n", lookahead);
  }
  char *post_amp_f = get_value_by(cfg, "limiter", "post_amp");
  if (post_amp_f) {
    post_amp = atof(post_amp_f);
    printf("post amp: %f\n", post_amp);
  }
  char *limit_value_f = get_value_by(cfg, "limiter", "limit");
  if (limit_value_f) {
    limit_value_head = atof(limit_value_f);
    printf("limit: %f\n", limit_value_head);
  }

  char *mlt_ratio_f = get_value_by(cfg, "limiter", "ratio");
  if (mlt_ratio_f) {
    mlt_ratio = atof(mlt_ratio_f);
    printf("multiband compressor ratio: %f\n", mlt_ratio);
  }

  // gain controller
  char *attack_f = get_value_by(cfg, "agc", "attack");
  if (attack_f) {
    attack = atof(attack_f);
    printf("attack: %f\n", attack);
  }
  char *release_f = get_value_by(cfg, "agc", "release");
  if (release_f) {
    release = atof(release_f);
    printf("release: %f\n", release);
  }
  char *target_f = get_value_by(cfg, "agc", "target");
  if (target_f) {
    target = atof(target_f);
    printf("target: %f\n", target);
  }
  char *noise_th_f = get_value_by(cfg, "agc", "noise_th");
  if (noise_th_f) {
    noise_th = atof(noise_th_f);
    printf("noise th: %f\n", noise_th);
  }

  // high pass filter
  char *alpha_f = get_value_by(cfg, "highpass", "alpha");
  if (alpha_f) {
    alpha = atof(alpha_f);
    printf("alpha: %f\n", alpha);
  }
  // bass boost
  char *bass_boost_f = get_value_by(cfg, "bassboost", "boost");
  if (bass_boost_f) {
    bass_boost = atof(bass_boost_f);
    printf("bass boost: %f\n", bass_boost);
  }

  free_cfg_mem(cfg);
}
// setup the eq and limiter release
void setup_from_config(float *eq, float *release, float *attack, float *limit,
                       char *file) {

  CfgRaster cfg = read_cfg_file(file);
  if (!cfg)
    return;
  char val[13];
  for (int i = 0; i < bins; i++) {
    sprintf(val, "%d", i);

    char *e_val = get_value_by(cfg, "eq", val);
    char *r_val = get_value_by(cfg, "release", val);
    char *a_val = get_value_by(cfg, "attack", val);
    char *thrsh = get_value_by(cfg, "threshold", val);
    if (e_val) {
      eq[i] = atof(e_val);
      printf("eq %d: %f\n", i, eq[i]);
    }
    if (r_val) {
      release[i] = atof(r_val);
      printf("release %d: %.10f\n", i, release[i]);
    }
    if (a_val) {
      attack[i] = atof(a_val);
      printf("attack: %d: %.10f\n", i, attack[i]);
    }
    if (thrsh) {
      limit[i] = atof(thrsh);
      printf("threshold: %d: %.10f\n", i, limit[i]);
    }
  }

  free_cfg_mem(cfg);
}
int main(int argn, char *argv[]) {

  snprintf(active_RT,64,"Vostok Telekom");
  if (argn >= 2) {
    setup_globals_from_config(argv[1]);
  } else {
    sprintf(recording, "default");
    sprintf(playback, "default");
  }
  pre_set_settings();


  int mpx_b = 189999;

  int ch1 = 2;
  int ch2 = 2;
  int rate1 = 48000;  // mandatory
  int rate2 = 192000; // mandatory
  int input_buffer_prop = rate2 / rate1;
  int i_buffer_size = rate1 / input_buffer_prop;
  int half_b = i_buffer_size / 2;

  float ratio = ((float)((i_buffer_size + discard_samples) / 2.0f)) /
                ((float)(i_buffer_size / 2.0f));

  int *sample_buff = malloc(sizeof(int) * (i_buffer_size + discard_samples));
  memset(sample_buff, 0, sizeof(int) * (i_buffer_size + discard_samples));
  int samp_size = i_buffer_size + discard_samples;

  int *recbuff = malloc(sizeof(int) * (i_buffer_size));
  int *recbuff_end = recbuff + i_buffer_size;
  memset(recbuff, 0, sizeof(int) * (i_buffer_size));
  float *midbuff_m = malloc(sizeof(float) * half_b);
  float *midbuff_s = malloc(sizeof(float) * half_b);
  memset(midbuff_m, 0, sizeof(float) * half_b);
  memset(midbuff_s, 0, sizeof(float) * half_b);
  int *output = malloc(sizeof(int) * rate1);

  // equalizer, programatically controlled
  float eq[bins];
  float eq_s[bins];
  pre_eq = malloc(sizeof(float) * bins);
  l_release = malloc(sizeof(float) * bins);
  l_attack = malloc(sizeof(float) * bins);
  for (int i = 0; i < bins; i++) {
    eq[i] = 1;
    eq_s[i] = 1;
    pre_eq[i] = 1;
    l_release[i] = 0.0001;
    l_attack[i] = 0.5;
  }
  float *limit_value = malloc(sizeof(float) * bins);
  for (int i = 0; i < bins; i++) {
    if (i == 0)
      limit_value[i] = limit_value_head / 2.0;
    else
      limit_value[i] = limit_value_head;
  }

  // user setting eq release attack and limit
  if (argn >= 2) {
    setup_from_config(pre_eq, l_release, l_attack, limit_value, argv[1]);
  }
  set_RDS_ps(PI_code, AF, TP, PTY, MS, DI, PS);
  set_RDS_rt(PI_code,AF,TP,PTY,active_RT);
  // configure the compressor to ignore frequencies above the AM cut off for am
  // transmitter
  if (am_transmitter) {
    decode_mpx = 0;
    pilot_amp = 0.0f;
    rds_amp = 0.0f;
    for (int i = 0; i < bins; i++) {
      float frequency = (i + 1) * (16000.0f / bins);
      if (frequency > am_cutoff) {
        limit_value[i] = 0.0f;
        eq[i] = 0.0f;
      }
    }
  }
  // MPX decoder simulator
  struct FM_MPX *mpx = FM_MPX_decode_init(rate2);

  // fast lookahead composite clipper
  // stokemask

  // FFT resampling mono
  struct FFT_rsmp *rsmp =
      FFT_resample_init(bins, lookahead, 1000, 16000, bass_cut, rate1);
  struct FFT_rsmp *rsmp_st =
      FFT_resample_init(bins, lookahead, 1000, 16000, bass_cut, rate1);
  // gain controller
  struct Gain_Control *gc =
      gain_control_init(attack, release, target, noise_th);

  // 19khz protection
  int filters = 100;
  float step = 6000.0 / filters;
  float start = 16000.0;
  struct Notch **stproc = malloc(filters * sizeof(struct Notch));
  for (int i = 0; i < filters; i++) {

    stproc[i] = Notch_init(start, 120.0, rate2);
    start += step;
  }

  // final low pass
  struct LP *anti_alias = LP_init(53500.0, 0.50980f, rate2);
  struct LP *anti_alias1 = LP_init(53500.0, 0.60134f, rate2);
  struct LP *anti_alias2 = LP_init(53500.0, 0.89998f, rate2);
  struct LP *anti_alias3 = LP_init(53500.0, 2.56292f, rate2);

  // am transmitter filters
  struct LP *amcf = LP_init(am_cutoff, 0.50980f, rate2);
  struct LP *amcf1 = LP_init(am_cutoff, 0.60134f, rate2);
  struct LP *amcf2 = LP_init(am_cutoff, 0.89998f, rate2);
  struct LP *amcf3 = LP_init(am_cutoff, 2.56292f, rate2);

  // stereo matrix regulator and composite limiter

  // mpx syntheizer

  long double shifter_19 = ((19000.0) / (rate2 * 4.0)) * (2.0 * M_PI);
  long double shifter_38 = shifter_19 * 2.0;
  long double shifter_57 = shifter_19 * 3.0;
  long double shifter_2 = shifter_19 / 16.0;

  float *synth_19 = malloc(sizeof(float) * mpx_b);
  float *synth_38 = malloc(sizeof(float) * mpx_b);
  float *synth_57 = malloc(sizeof(float) * mpx_b);
  float *synth_2 = malloc(sizeof(float) * mpx_b);

  float *synth_38_i = synth_38;
  float *synth_57_i = synth_57;
  float *synth_19_i = synth_19;
  float *synth_2_i = synth_2;
  long double count = 0;
  for (int i = 0; i < mpx_b; i++) {
    long double a19 = 0;
    long double a38 = 0;
    long double a57 = 0;
    long double a2 = 0;
    for (int i = 0; i < 4; i++) {
      a19 = a19 + sinl(shifter_19 * count);
      a38 = a38 + sinl(shifter_38 * count);
      a57 = a57 + sinl(shifter_57 * count);
      a2 = a2 + sinl(shifter_2 * count);
      count = count + 1.0;
    }
    *synth_2_i = a2 / 4.0;
    *synth_57_i = a57 / 4.0;
    *synth_19_i = a19 / 4.0;
    *synth_38_i = a38 / 4.0;
    synth_2_i++;
    synth_57_i++;
    synth_19_i++;
    synth_38_i++;
  }

  float rds_waveform_approx_e = rds_setup_ramp(synth_2, mpx_b);
  printf("rds waveform approximation error: %f\n", rds_waveform_approx_e);
  if (setup_alsa_pipe(recording, playback, &ch1, &ch2, &rate1, &rate2, rate1) ==
      -1) {
    printf("alsa error\n");
    goto exit;
  } else {
    printf("started main thread\n");
  }

  printf("rate1: %d rate2: %d\n", rate1, rate2);

  float limit_audio = (1 - (pilot_amp + rds_amp));
  float rds_v = rds_amp * int_value;
  float pilot_v = pilot_amp * int_value;
  int mpx_count = 0;
  int rds_data_ready = 0;
  while (1) {

    int status;
    if (!discard_samples)
      status = get_audio(recbuff, i_buffer_size);
    else
      status = get_audio(sample_buff, samp_size);

    if (status < 0) {
      continue;
    }

    if (discard_samples) {
      int samp_size_s = samp_size >> 1;
      int scount = 0;
      for (int i = 0; i < i_buffer_size; i = i + 2) {
        float exact_index = scount * ratio;
        int base1 = (int)exact_index;
        if (base1 >= samp_size_s - 1)
          base1 = samp_size_s - 1;
        float fraction = exact_index - base1;
        int top = base1 + 1;
        if (top >= samp_size_s)
          top = base1;
        int index1 = base1 * 2;
        int index_e = top * 2;
        recbuff[i] = (sample_buff[index1] * (1 - fraction)) +
                     fraction * (sample_buff[index_e]);
        recbuff[i + 1] = (sample_buff[index1 + 1] * (1 - fraction)) +
                         fraction * (sample_buff[index_e + 1]);
        scount++;
      }
    }
    // break the stereo signal into the L+R and L-R buffers
    float *i_mb = midbuff_m;
    float *i_sb = midbuff_s;
    set_gain_control(gc, target, attack, release, noise_th);
    for (int *sp = recbuff; sp < recbuff_end; sp = sp + 2) {

      float l = ((float)(*sp)) * pre_amp;
      float r = ((float)(*(sp + 1))) * pre_amp;

      // DC removal
      DC_l = DC_l * naDC + l * aDC;
      DC_r = DC_r * naDC + r * aDC;
      l = l - DC_l;
      r = r - DC_r;

      hpv_r = hpv_r * nalpha + r * alpha;
      hpv_l = hpv_l * nalpha + l * alpha;

      // AGC response frequency vs perceived amplitude flatten
      bhpv_r = bhpv_r * nagc_alpha + r * agc_alpha;
      bhpv_l = bhpv_l * nagc_alpha + l * agc_alpha;
      gain_control(gc, l - bhpv_l, r - bhpv_r);

      l = ((l - hpv_l) * nbass_boost + hpv_l * bass_boost) * gc->gain;
      r = ((r - hpv_r) * nbass_boost + hpv_r * bass_boost) * gc->gain;
      float sum = l + r;
      float diff = (l - r);

      *i_mb = sum;
      if (pilot_amp == 0.0f) {
        *i_sb = 0.0f;
      } else {
        *i_sb = diff;
      }
      i_mb++;
      i_sb++;
    }
    // calculate the i and r FFT coefficients for each
    i_mb = midbuff_m;
    i_sb = midbuff_s;

    for (int i = 0; i < half_b; i++) {

      float *amplitude_mono = resamp_pre_process(rsmp, *i_mb, pre_eq);

      float *amplitude_stereo = resamp_pre_process(rsmp_st, *i_sb, pre_eq);
      // link the image, sum all the bin amplitudes
      float *mono_ittr = amplitude_mono;
      for (float *st_ittr = amplitude_stereo; st_ittr < amplitude_stereo + bins;
           st_ittr++) {

        float mono = *mono_ittr;
        float stereo = *st_ittr;
        *st_ittr = mono + stereo;
        mono_ittr++;
      }

      adjust_eq(eq_s, amplitude_stereo, bins, limit_value, l_release, l_attack);
      float stval = resamp_get_signal(rsmp_st, eq_s, mlt_ratio);

      adjust_eq(eq, amplitude_stereo, bins, limit_value, l_release, l_attack);
      float val = resamp_get_signal(rsmp, eq, mlt_ratio);

      *i_mb = val * post_amp;
      *i_sb = stval * post_amp;
      i_mb++;
      i_sb++;
    }
    // sample up to 192khz and add the MPX signals

    int *oi = output;
    i_mb = midbuff_m;
    i_sb = midbuff_s;

    register float p_amp = (pilot_v);
    for (int i = 0; i < half_b; i++) {
      register float monod = *i_mb;
      register float stereod = (*i_sb);
      i_mb++;
      i_sb++;

      // put 8 samples for 192 khz
      for (int i2 = 0; i2 < 4; i2++) {
        register float w38 = synth_38[mpx_count];
        // lag the 19khz to follow the composite clipper
        register float w19 = synth_19[mpx_count];
        // oversampling mask 48khz to 192khz, do not make square waves in the
        // frequency domain
        register float w57 = synth_57[mpx_count];
        register float w2 = synth_2[mpx_count];

        register int mpx_prev = mpx_count - 1;
        if (mpx_prev < 0)
          mpx_prev = mpx_b - 1;

        register float w2_prev = synth_2[mpx_prev];

        register float stereo = 0.0f;
        register float mono = 0.0f;
        register int loop = mask_index;
        for (int i3 = 0; i3 < 4; i3++) {
          stereo = stereo + samp_mask_s[loop] * samp_mask[i3];
          mono = mono + samp_mask_m[loop] * samp_mask[i3];
          loop++;
          if (loop > 3)
            loop = 0;
        }
        samp_mask_s[mask_index] = stereod;
        samp_mask_m[mask_index] = monod;
        mask_index++;
        if (mask_index > 3)
          mask_index = 0;

        float composite;

        // hard_clip

        float pilot = w19 * p_amp;
        // composite clip algorithm, set to 1 for ignoring 38khz
        if (p_amp == 0.0f) {
          composite = mono;

        } else {
          composite = (w38 * stereo + mono);
        }
        composite = run_Clipper(composite, int_value);

        if (am_transmitter) {

          composite = LP_process(amcf, composite);
          composite = LP_process(amcf1, composite);
          composite = LP_process(amcf2, composite);
          composite = LP_process(amcf3, composite);

        } else {
          for (int i = 0; i < filters; i++) {
            composite = do_Notch(stproc[i], composite);
          }
          composite = LP_process(anti_alias, composite);
          composite = LP_process(anti_alias1, composite);
          composite = LP_process(anti_alias2, composite);
          composite = LP_process(anti_alias3, composite);
        }
        if (baseband_hpf_en) {
          baseband_hpf = baseband_hpf * (1.0 - baseband_alpha) +
                         composite * baseband_alpha;
          composite = composite - baseband_hpf;
        }
        composite = run_cleanup_Clipper(composite, int_value);

        float sample = (composite)*limit_audio;
        sample = sample + pilot;

        if (rds_amp != 0.0f) {
          register float rds_cval = w2;
          register float rds_pval = w2_prev;
          float rds_wave = rds_encoder_fsm(rds_pval, rds_cval, &rds_data_ready);
          rds_data_ready = 0;
          sample = sample + (rds_wave * w57) * rds_v;
        }

        if (sample > INT_MAX) {
          printf("main audio clip: %f %f\n", sample, int_value);
          sample = INT_MAX;
        }
        if (sample < INT_MIN) {

          printf("main audio clip: %f %f\n", sample, int_value);
          sample = INT_MIN;
        }

        // float sample = stereo+mono;

        if (decode_mpx) {
          int *R = oi++;
          int *L = oi++;
          FM_MPX_decode(mpx, sample, w38, L, R);

        } else {
          if (c1_MPX)
            *oi = sample;
          else
            *oi = 0;
          oi++;
          if (c2_MPX)
            *oi = sample;
          else
            *oi = 0;
          oi++;
        }
        mpx_count++;
        if (mpx_count >= mpx_b)
          mpx_count = 0;
      }
    }
    status = queue_audio(output);
  }

exit:
  for (int i = 0; i < filters; i++) {
    free(stproc[i]);
  }
  free(limit_value);
  free(stproc);
  free(anti_alias);
  free(anti_alias1);
  free(anti_alias2);
  free(anti_alias3);

  free(amcf);
  free(amcf1);
  free(amcf2);
  free(amcf3);

  printf("free filters\n");
  free_resamp(rsmp);
  free_resamp(rsmp_st);
  printf("free compressor\n");

  free(sample_buff);

  free_gain_control(gc);

  // if(stokke)
  //  free_Lookahead(stokke);
  // if(mono_delay)
  // free_Lookahead(mono_delay);

  FM_MPX_decode_free(mpx);

  free(pre_eq);
  free(recbuff);
  free(midbuff_m);
  free(midbuff_s);
  free(output);
  free(synth_19);
  free(synth_38);
  free(synth_57);
  free(synth_2);
  free(l_release);
  free(l_attack);
  printf("free components\n");
  alsa_pipe_exit();
}
