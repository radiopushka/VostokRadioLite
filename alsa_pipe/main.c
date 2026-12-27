#include "alsaconf.c"
#include "socket.c"
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "alsa_pipe.h"

int *input_buffer = NULL;
int *input_buffer_helper = NULL;
int *input_end_ptr = NULL;
unsigned int data_in_buffer = 0;
unsigned int buffer_space = 0;
unsigned int start_point = 0;
pthread_mutex_t write_access;
pthread_mutex_t pipe_access;
pthread_mutex_t clock_access;
pthread_cond_t clock_cond;

snd_pcm_t *input = NULL;
snd_pcm_t *output = NULL;

int de_signal = 0;

unsigned int forward_buffer_size = 1500; // set from main function
// set here via cpu and sound card specs:
#define STEP_BACK 2
#define SINK_BACK 10
#define DROPPING 5

unsigned int step_back = 0;
unsigned int sink_back = 0;
unsigned int start_drop = 0;
int *tmp_buff;

unsigned int empty_size = 15;
int *empty_buff;

int input_channels = 1;
int output_channels = 1;

pthread_t playback_thread;

unsigned int sink_state = 0;
unsigned int logged = 20; // latency
// extra space for overflows
//
int rate = 48000;
int memcpy_size = 1;

volatile int GOV_sample_clock = 0;

int pcm_write(int *data, unsigned int size) {

  snd_pcm_t *ptr_cpy = NULL;

  pthread_mutex_lock(&pipe_access);
  if (de_signal == 1) {
    pthread_mutex_unlock(&pipe_access);
    return -1;
  }
  ptr_cpy = output;
  pthread_mutex_unlock(&pipe_access);
  if (ptr_cpy == NULL) {
    return -1;
  }

  unsigned int bsize = size;
  if (output_channels > 1) {
    bsize = bsize >> 1;
  }

  int status;
  if ((status = snd_pcm_writei(ptr_cpy, data, bsize)) == -EPIPE) {
    snd_pcm_drain(output);
    snd_pcm_recover(ptr_cpy, status, 1);
    snd_pcm_prepare(ptr_cpy);
  }
  pthread_mutex_lock(&clock_access);
  GOV_sample_clock++;
  pthread_cond_signal(&clock_cond);
  pthread_mutex_unlock(&clock_access);
  return 1;
}

int forward_audio() {
  if (de_signal == 1)
    return -1;

  unsigned int data_in_buff = 0;
  pthread_mutex_lock(&write_access);
  data_in_buff = data_in_buffer;
  // start to drop frames if buffer is close to underflowing
  // buffer underflow
  if ((data_in_buff < step_back && sink_state == 0) ||
      (data_in_buff < sink_back && sink_state == 1)) {

    pthread_mutex_unlock(&write_access);
    if (pcm_write(empty_buff, forward_buffer_size) == -1) {
      return -1;
    }
    sink_state = 1;

    return 1;
  }
  if (data_in_buff >= sink_back && sink_state == 1) {
    printf("underflow re synced\n");
    // snd_pcm_drain(output);
    sink_state = 0;
  }

  int *start_ptr = input_end_ptr - forward_buffer_size;
  unsigned int nosize = (start_ptr - input_buffer) * sizeof(int);
  memcpy(tmp_buff, start_ptr, memcpy_size);

  if (data_in_buffer != 0) {
    memcpy(input_buffer_helper, input_buffer, nosize);
    memcpy(input_buffer + forward_buffer_size, input_buffer_helper, nosize);
    memset(input_buffer, 0, memcpy_size);

    data_in_buffer = data_in_buffer - forward_buffer_size;
    start_point = start_point + forward_buffer_size;
  }

  // printf("write\n");
  pthread_mutex_unlock(&write_access);
  if (pcm_write(tmp_buff, forward_buffer_size) == -1) {
    return -1;
  }

  return 1;
}

char playback_iface_v[32];
void *audio_thread_cont(void *arg) {
  pthread_detach(pthread_self());
  snd_pcm_open(&output, playback_iface_v, SND_PCM_STREAM_PLAYBACK, 0);

  unsigned int output_rate = rate;
  int channels = 2;
  configure_sound_card(output, forward_buffer_size * STEP_BACK,
                       (unsigned int *)&output_rate, &channels,
                       SND_PCM_FORMAT_S32_LE);

  snd_pcm_prepare(output);
  if (input)
    snd_pcm_link(input, output);

  int status = 0;
  while (status != -1 && de_signal != 1) {
    status = forward_audio();
  }

  snd_pcm_hw_free(output);
  snd_pcm_close(output);
  return NULL;
}

int queue_overflow = 0;
int queue_audio(int *data) {
  pthread_mutex_lock(&write_access);

  // printf("%d %d\n",start_point,data_in_buffer);
  if (queue_overflow == 1) {
    if (data_in_buffer <= start_drop) {
      queue_overflow = 0;
      printf("overflow\n");
    } else {
      printf("overflow discard\n");
      pthread_mutex_unlock(&write_access);
      return 1;
    }
  }
  if (buffer_space < data_in_buffer) {
    pthread_mutex_unlock(&write_access);
    queue_overflow = 1;
    return 2;
  }

  if (start_point == 0) {

    queue_overflow = 1;
    pthread_mutex_unlock(&write_access);
    return 2;
  }
  // printf("%d %d\n",start_point,forward_buffer_size*SINK_BACK);
  /*if(synced==1){
    synced=0;
    printf("synced\n");
  }
  if(unsynced==1){
    unsynced=0;
    printf("unsynced\n");

  }*/

  // printf("%d %d\n",data_in_buffer,data_in_buffer);
  memcpy(input_buffer + start_point, data, memcpy_size);
  if (start_point != 0) {
    start_point = start_point - forward_buffer_size;
    data_in_buffer = data_in_buffer + forward_buffer_size;
  }

  // printf("new data\n");

  pthread_mutex_unlock(&write_access);
  return 1;
}

int get_audio(int *data, int local_buffer_size) {
  unsigned int bsize = forward_buffer_size;
  if (local_buffer_size > 0) {
    bsize = local_buffer_size;
  }

  if (input == NULL) {
    // webserver, time readings on the governer clock of the DAC

    pthread_mutex_lock(&clock_access);
    while (GOV_sample_clock == 0) {
      pthread_cond_wait(&clock_cond, &clock_access);
    }
    GOV_sample_clock = 0;
    pthread_mutex_unlock(&clock_access);

    return snd_audio_rx(data, bsize);
  }

  if (input_channels > 1) {
    bsize = bsize >> 1;
  }

  int status;
  if ((status = snd_pcm_readi(input, data, bsize)) < 0) {
    snd_pcm_recover(input, status, 1);
    return -1;
  }
  return 1;
}

void set_latency(int latency_buffers) {
  logged = (unsigned int)latency_buffers;
}

int setup_alsa_pipe(char *recording_iface, char *playback_iface,
                    int *channels_in, int *channels_out, int *input_rate,
                    int *output_rate, int buffer_Size) {

  // needed to configure alsa parameters
  forward_buffer_size = (unsigned int)buffer_Size;
  step_back = STEP_BACK * forward_buffer_size;
  sink_back = forward_buffer_size * SINK_BACK;
  start_drop = forward_buffer_size * DROPPING;
  memcpy_size = forward_buffer_size * sizeof(int);

  // if recording interface is network
  // alpine linux snd-aloop kernel module bug work around
  if (strcmp(recording_iface, "net") == 0) {
    input = NULL;
    int i;
    for (i = 0; i < 10; i++) {
      if (setup_connection() > 0)
        break;
      printf("connection failed retrying\n");
    }
    if (i == 10)
      return -1;

  } else {

    if (snd_pcm_open(&input, recording_iface, SND_PCM_STREAM_CAPTURE, 0) < 0) {
      printf("unable to open recording interface\n");
      return -1;
    }
  }

  // alsa stuff

  if (snd_pcm_open(&output, playback_iface, SND_PCM_STREAM_PLAYBACK, 0) < 0) {
    printf("unable to open playback interface\n");
    return -1;
  }
  if (input)
    if (configure_sound_card(input, forward_buffer_size * STEP_BACK,
                             (unsigned int *)input_rate, channels_in,
                             SND_PCM_FORMAT_S32_LE) < 0) {
      printf("record config failed \n");
      return -1;
    }
  // check all parameters
  if (configure_sound_card(output, forward_buffer_size * STEP_BACK,
                           (unsigned int *)output_rate, channels_out,
                           SND_PCM_FORMAT_S32_LE) < 0) {
    printf("play config failed \n");
    return -1;
  }

  sprintf(playback_iface_v, "%s", playback_iface);

  rate = *output_rate;
  if (input)
    snd_pcm_prepare(input);

  // free this output and create it again in the separate thread
  // hack to fix alsa bugs
  snd_pcm_hw_free(output);
  snd_pcm_close(output);

  output_channels = *channels_out;
  input_channels = *channels_in;

  buffer_space = forward_buffer_size * logged;
  start_point = forward_buffer_size * (logged - 1);
  data_in_buffer = 0;
  input_buffer = malloc(sizeof(int) * (buffer_space + 1));
  input_buffer_helper = malloc(sizeof(int) * (buffer_space + 1));
  input_end_ptr = input_buffer + buffer_space;

  tmp_buff = malloc(sizeof(int) * buffer_Size);
  empty_buff = malloc(sizeof(int) * buffer_Size);

  memset(empty_buff, 0, sizeof(int) * buffer_Size);

  pthread_mutex_init(&write_access, NULL);
  pthread_mutex_init(&pipe_access, NULL);
  pthread_mutex_init(&clock_access, NULL);
  pthread_cond_init(&clock_cond, NULL);
  pthread_mutex_unlock(&write_access);
  pthread_mutex_unlock(&pipe_access);
  pthread_mutex_unlock(&clock_access);

  pthread_create(&playback_thread, NULL, &audio_thread_cont, NULL);

  return 1;
}

void alsa_pipe_exit() {

  pthread_mutex_lock(&pipe_access);
  de_signal = 1;
  pthread_mutex_unlock(&pipe_access);

  pthread_join(playback_thread, NULL);

  printf("joining thread\n");
  // pthread_destroy(playback_thread);

  if (input) {
    snd_pcm_hw_free(input);
    snd_pcm_close(input);
  } else {
    close_sock();
  }

  printf("freeing alsa mutexes\n");
  snd_config_update_free_global();

  pthread_mutex_destroy(&pipe_access);
  pthread_mutex_destroy(&clock_access);
  pthread_mutex_destroy(&write_access);
  pthread_cond_destroy(&clock_cond);

  printf("freeing alsa buffers\n");

  free(input_buffer);
  free(input_buffer_helper);
  free(tmp_buff);
  free(empty_buff);
}
