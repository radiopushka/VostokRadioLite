#ifndef NOTCH
#define NOTCH

struct Notch {
    float b0, b1, b2, a1, a2;
    float s1, s2;   /* DF2T state */
};

struct LP {
    float b0, b1, b2, a1, a2, s1, s2;
};


struct Notch *Notch_init(float center, float bandwidth, float srate);

// get the audio signal after fourier resampling
float do_Notch(struct Notch *rsmp, float input);

struct LP *LP_init(float cutoff, float Q, float srate);

float LP_process(struct LP *lp, float input);

#endif
