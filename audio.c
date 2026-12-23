#include "alsa_pipe/alsa_pipe.h"
#include "./FFT/FFT.h"
#include "./EQ_max_algorithm/maxim.h"
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "./anti-alias/aliasing.h"
#include "./matrix_controller/head.h"
#include "./lookahead/lookahead.h"
#include "./Notch/notch.h"

//the Raspberry Pi will have no cli control, purely config file based
//CPU is limited
#include "./config_file/config.h"


char recording[32];
char playback[32];

const float int_value = 2147400000.0;
const float nint_value = -2147400000.0;
//rates fixed to 48khz and 192 khz
//
//user settings:
float pilot_amp = 0.15;
float neg_mod = 0.0;
int c1_MPX = 1;
int c2_MPX = 1;
float bass_cut = 80.0f;
//post AGC limiter amp and image spectral limiter
float activate = 0.5;
float pre_amp = 0.7;
float post_amp =  1;
float limit_value = 2.3e9;
float* l_release;
float* l_attack;
float harmonic_diff = 0.6;
int lookahead = 3;
float mlt_ratio = 0.4;
//the raspberry pi zero can do 9 bins max
int bins = 9;//valid values: 5,9,15,30,45
//pre limiter equalization
float* pre_eq;
//gain controller
float attack = 0.03;
float release = 0.003;
float target = 6e9;//3e9 for pi zero and 6e9 for normal setups
float noise_th = 2e6;


//mono to st_ratio
float stereo_ratio = 0.3;


//high pass filter
float alpha = (400.0)/48000.0;
float nalpha;//10hz
float hpv_l = 0;
float hpv_r = 0;

//baseband high pass filter
float baseband_hpf = 0;
int baseband_hpf_en=0;
float baseband_alpha=0;

//AGC response curve, roll off around 300Hz
const float agc_alpha=300.0/48000.0;
float nagc_alpha=1.0-agc_alpha;
float bhpv_l = 0;
float bhpv_r = 0;
float bass_boost = 0.4;
float nbass_boost;

//DC removal
float DC_l=0;
float DC_r=0;
float aDC=0.0000001;
float naDC=1.0-0.0000001;

//38khz limit
float stereo_limit=0.5*int_value;
float stereo_release=0.1;
int stereo_lookahead=3;



//AGC response
//float agc_hpf=0.001;
//float nagc_hpf=1-agc_hpf;
//
//
//simple stokemask
float prev_comp=0.0;
float stmultiplier=1.0;

//sampling mask
float samp_mask[]={0.1667f,0.3333f,0.3333f,0.1667f};
int mask_index=0;
float samp_mask_s[]={0.0f,0.0f,0.0f,0.0f};
float samp_mask_m[]={0.0f,0.0f,0.0f,0.0f};

//anti aliasing for composite signals
int mpx_anti_alias = 1;
int composite_alg=0;
double cv_frame[] = {0.1,0.8,0.1};

float composite_release = 0.0001;
int composite_lookahead = 10;
//sample rate tunning
int discard_samples = 0;
//so that we can call this later from a gui
void pre_set_settings(){
    nalpha = 1-alpha;
    nbass_boost = 1-bass_boost;
}
void setup_globals_from_config(char* file){
    CfgRaster cfg = read_cfg_file(file);
    if(!cfg){
        printf("config file not found\n");
        return;
    }

    //audio playback recording
    char* recording_f = get_value_by(cfg,"audio","iface");
    char* playback_f = get_value_by(cfg,"audio","oface");
    if(recording_f)
        sprintf(recording,"%s",recording_f);
    if(playback_f)
        sprintf(playback,"%s",playback_f);
    printf("read config\n");
    printf("playback: %s, rec: %s\n",playback,recording);

    //clock tunning
    char* sample_f = get_value_by(cfg,"audio","discard_samples");
    if(sample_f){
        discard_samples = atoi(sample_f)*2;
        printf("sample discard: %d\n",discard_samples/2);
    }
    //MPX settings
    char* pilot_amp_f = get_value_by(cfg,"MPX","pilot_amp");
    if(pilot_amp_f){
        pilot_amp = atof(pilot_amp_f);
        printf("pilot amp: %f\n",pilot_amp);
    }

    char* stereo_ratio_f = get_value_by(cfg,"MPX","stereo_ratio");
    if(stereo_ratio_f){
        stereo_ratio = atof(stereo_ratio_f);
        printf("stereo ratio: %f\n",stereo_ratio);
    }
    char* negmod_f = get_value_by(cfg,"MPX","negmod");
    if(negmod_f){
        neg_mod = atof(negmod_f);
        printf("pilot tone negative modulation: %f\n",neg_mod);
    }

    char* c1_mpx_f = get_value_by(cfg,"MPX","c1_mpx");
    if(c1_mpx_f){
        c1_MPX = atof(c1_mpx_f);
        printf("channel 1 MPX: %d\n",c1_MPX);
    }
    char* c2_mpx_f = get_value_by(cfg,"MPX","c2_mpx");
    if(c2_mpx_f){
        c2_MPX = atof(c2_mpx_f);
        printf("channel 1 MPX: %d\n",c2_MPX);
    }
    char* alias_f = get_value_by(cfg,"MPX","antialias");
    if(alias_f){
        mpx_anti_alias = atoi(alias_f);
        printf("composite anti-aliasing %d\n",mpx_anti_alias);
    }
    char* aliasw1_f = get_value_by(cfg,"MPX","a0");
    if(aliasw1_f){
        cv_frame[0] = atof(aliasw1_f);
        printf("aliasing buffer 0:%f\n",cv_frame[0]);
    }
    char* aliasw2_f = get_value_by(cfg,"MPX","a1");
    if(aliasw2_f){
        cv_frame[1] = atof(aliasw2_f);
        printf("aliasing buffer 1:%f\n",cv_frame[1]);
    }
    char* aliasw3_f = get_value_by(cfg,"MPX","a2");
    if(aliasw3_f){
        cv_frame[2] = atof(aliasw3_f);
        printf("aliasing buffer 2:%f\n",cv_frame[2]);
    }


    char* cmplim_f = get_value_by(cfg,"MPX","lookahead");
    if(cmplim_f){
        composite_lookahead = atoi(cmplim_f);
        printf("composite lookahead:%d\n",composite_lookahead);
    }
    char* cmprl_f = get_value_by(cfg,"MPX","release");
    if(cmprl_f){
        composite_release = atof(cmprl_f);
        printf("composite release:%f\n",composite_release);
    }
    char* stl_f = get_value_by(cfg,"MPX","stereo_limit");
    if(stl_f){
        stereo_limit = atof(stl_f);
        printf("38khz preliminary limit:%f\n",stereo_limit);
    }
    char* sth_f = get_value_by(cfg,"MPX","stereo_lookahead");
    if(sth_f){
        stereo_lookahead = atoi(sth_f);
        printf("38khz preliminary lookahead:%d\n",stereo_lookahead);
    }
   char* sthl_f = get_value_by(cfg,"MPX","stereo_release");
    if(sthl_f){
        stereo_release = atof(sthl_f);
        printf("38khz preliminary release:%f\n",stereo_release);
    }
    char* calg_f = get_value_by(cfg,"MPX","composite_alg");
    if(calg_f){
        composite_alg = atof(calg_f);
        if(composite_alg){

          printf("composite clipping algorithm: L+R and L-R domain clipping, 38khz added later\n");
        }else{

          printf("composite clipping algorithm: clipping with 38khz\n");
        }
    }
    char* baseband_hpf_en_f = get_value_by(cfg,"MPX","baseband_hpf_en");
    if(baseband_hpf_en_f){
        baseband_hpf_en=1;

          printf("baseband_highpass\n");
    }
  char* baseband_hpf_en_freq = get_value_by(cfg,"MPX","baseband_hpf_freq");
    if(baseband_hpf_en_freq){
        float bs_f=atof(baseband_hpf_en_freq);
        baseband_alpha=bs_f/192000.0;

    }













    //limiter
    char* pre_amp_f = get_value_by(cfg,"limiter","pre_amp");
    if(pre_amp_f){
        pre_amp = atof(pre_amp_f);
        printf("pre amp: %f\n",pre_amp);
    }
    char* bass_cut_f = get_value_by(cfg,"limiter","basscut");
    if(bass_cut_f){
        bass_cut = atof(bass_cut_f);
        printf("pre limiter bass cut(Hz): %f\n",bass_cut);
    }

    char* lookahead_f = get_value_by(cfg,"limiter","lookahead");
    if(lookahead_f){
        lookahead = atoi(lookahead_f);
        printf("lookahead: %d\n",lookahead);
    }
    char* post_amp_f = get_value_by(cfg,"limiter","post_amp");
    if(post_amp_f){
        post_amp = atof(post_amp_f);
        printf("post amp: %f\n",post_amp);
    }
    char* limit_value_f = get_value_by(cfg,"limiter","limit");
    if(limit_value_f){
        limit_value = atof(limit_value_f);
        printf("limit: %f\n",limit_value);
    }
    char* harmonic_diff_f = get_value_by(cfg,"limiter","save_harmonics");
    if(harmonic_diff_f){
        harmonic_diff = atof(harmonic_diff_f);
        printf("harmonic diff: %f\n",harmonic_diff);
    }
    char* activate_f = get_value_by(cfg,"limiter","activate");
    if(activate_f){
        activate = atof(activate_f);
        printf("composite clip activate threshold: %f\n",activate);
    }

    char* mlt_ratio_f = get_value_by(cfg,"limiter","ratio");
    if(mlt_ratio_f){
        mlt_ratio = atof(mlt_ratio_f);
        printf("multiband limiter/compressor ratio: %f\n",mlt_ratio);
    }

    char* bins_f = get_value_by(cfg,"limiter","bins");
    if(bins_f){
        int bin_r = atoi(bins_f);
        if(bin_r == 5 || bin_r == 9 || bin_r == 15 || bin_r == 30 || bin_r == 45){
            bins = bin_r;
        }
        printf("bins: %d\n",bins);
    }

    //gain controller
    char* attack_f = get_value_by(cfg,"agc","attack");
    if(attack_f){
        attack = atof(attack_f);
        printf("attack: %f\n",attack);
    }
    char* release_f = get_value_by(cfg,"agc","release");
    if(release_f){
        release = atof(release_f);
        printf("release: %f\n",release);
    }
    char* target_f = get_value_by(cfg,"agc","target");
    if(target_f){
        target = atof(target_f);
        printf("target: %f\n",target);
    }
    char* noise_th_f = get_value_by(cfg,"agc","noise_th");
    if(noise_th_f){
        noise_th = atof(noise_th_f);
        printf("noise th: %f\n",noise_th);
    }

    //high pass filter
    char* alpha_f = get_value_by(cfg,"highpass","alpha");
    if(alpha_f){
        alpha = atof(alpha_f);
        printf("alpha: %f\n",alpha);
    }
    //bass boost
    char* bass_boost_f = get_value_by(cfg,"bassboost","boost");
    if(bass_boost_f){
        bass_boost = atof(bass_boost_f);
        printf("bass boost: %f\n",bass_boost);
    }

    free_cfg_mem(cfg);

}
//setup the eq and limiter release
void setup_from_config(float* eq,float* release,float* attack,char* file){

    CfgRaster cfg = read_cfg_file(file);
    if(!cfg)
        return;
    char val[13];
    for(int i = 0;i<bins;i++){
        sprintf(val,"%d",i);

        char* e_val = get_value_by(cfg,"eq",val);
        char* r_val = get_value_by(cfg,"release",val);
        char* a_val = get_value_by(cfg,"attack",val);
        if(e_val){
            eq[i] = atof(e_val);
            printf("eq %d: %f\n",i,eq[i]);
        }
        if(r_val){
            release[i] = atof(r_val);
            printf("release %d: %.10f\n",i,release[i]);
        }
        if(a_val){
          attack[i] = atof(a_val);
          printf("attack: %d: %.10f\n",i,attack[i]);
        }

    }

    free_cfg_mem(cfg);

}
int main(int argn,char* argv[]){

    if(argn >= 2){
            setup_globals_from_config(argv[1]);
    }else{
        sprintf(recording,"default");
        sprintf(playback,"default");
    }
    pre_set_settings();

    int mpx_b = 189999;

    int ch1 = 2;
    int ch2 = 2;
    int rate1 = 48000;// mandatory
    int rate2 = 192000;// mandatory
    int input_buffer_prop = rate2/rate1;
    int i_buffer_size = rate1/input_buffer_prop;
    int half_b = i_buffer_size/2;

    float ratio = ((float)((i_buffer_size+discard_samples)/2.0f))/((float)(i_buffer_size/2.0f));


    int* sample_buff = malloc(sizeof(int)*(i_buffer_size+discard_samples));
    memset(sample_buff,0, sizeof(int)*(i_buffer_size+discard_samples));
    int samp_size = i_buffer_size+discard_samples;

    int* recbuff = malloc(sizeof(int)*(i_buffer_size));
    int* recbuff_end = recbuff+i_buffer_size;
    memset(recbuff,0, sizeof(int)*(i_buffer_size));
    float* midbuff_m = malloc(sizeof(float)*half_b);
    float* midbuff_s = malloc(sizeof(float)*half_b);
    memset(midbuff_m,0,sizeof(float)*half_b);
    memset(midbuff_s,0,sizeof(float)*half_b);
    int* output = malloc(sizeof(int)*rate1);


    //equalizer, programatically controlled
    float eq[bins];
    float eq_s[bins];
    float eq_helper[bins];
    float eq_helper_s[bins];
    pre_eq = malloc(sizeof(float)*bins);
    l_release = malloc(sizeof(float)*bins);
    l_attack = malloc(sizeof(float)*bins);
    for(int i = 0;i<bins;i++){
        eq[i] = 1;
        eq_s[i] = 1;
        pre_eq[i] = 1;
        l_release[i] = 0.0001;
        l_attack[i] = 0.5;
    }
    //user setting eq

    //default setting eq 45 bins
    /*
    pre_eq[0]=0.0001;
    pre_eq[1]=0.001;
    pre_eq[2]=0.001;
    pre_eq[3]=0.001;
    pre_eq[4]=0.001;
    pre_eq[5]=0.1;
    pre_eq[6]=0.6;
    pre_eq[7]=0.8;
    pre_eq[8]=0.9;

    pre_eq[40]=1.5;
    pre_eq[41]=1.5;
    pre_eq[43]=1.5;
    pre_eq[44]=1.5;
    */

    //default setting for eq 9 bins
    /*if(bins == 9){
        pre_eq[0]=0.005;
        pre_eq[1]=0.2;
        pre_eq[2]=0.7;
        pre_eq[3]=0.75;
        pre_eq[4]=0.78;
        pre_eq[5]=0.8;
        pre_eq[6]=1;
        pre_eq[7]=1.1;
        pre_eq[8]=1.1;
        //release settings:
        l_release[0]=0.0000001;
        l_release[1]=0.0001;
    }*/
    //user setting eq and release
    if(argn >= 2){
        setup_from_config(pre_eq,l_release,l_attack,argv[1]);
    }

  //fast lookahead composite clipper
  //stokemask

    //FFT resampling mono
    struct FFT_rsmp *rsmp = FFT_resample_init(bins,lookahead, 1000, 16000,bass_cut, rate1);
    struct FFT_rsmp *rsmp_st = FFT_resample_init(bins,lookahead, 1000, 16000,bass_cut, rate1);
    //gain controller
    struct Gain_Control *gc = gain_control_init(attack,release,target,noise_th);
    //anti aliasing to remove nasty waveforms
    struct anti_aliasing* aa_m ;
    struct anti_aliasing* aa_s ;

    //lookahead limiters
    // for mono+38khz
    struct Lookahead* cmpl=init_Lookahead(composite_lookahead);
   //the closest thing to stokkemask
   //limit the amplitude of 38khz;
    //struct Lookahead* stokke=init_Lookahead(stereo_lookahead);
    //struct Lookahead* mono_delay=init_Lookahead(stereo_lookahead);
    struct Lookahead* composite_delay=init_Lookahead(composite_lookahead);

    //19khz protection
    int filters=100;
    float step=6000.0/filters;
    float start=16000.0;
    struct Notch** stproc=malloc(filters*sizeof(struct Notch));
    for(int i=0;i<filters;i++){

      stproc[i]=Notch_init(start,120.0,rate2);
      start+=step;
    }

    struct LP* anti_alias=LP_init(53500.0,0.50980f,rate2);
    struct LP* anti_alias1=LP_init(53500.0,0.60134f,rate2);
    struct LP* anti_alias2=LP_init(53500.0,0.89998f,rate2);
    struct LP* anti_alias3=LP_init(53500.0,2.56292f,rate2);

    if(mpx_anti_alias){
        aa_m=anti_aliasing_init(cv_frame,3);
        aa_s=anti_aliasing_init(cv_frame,3);

    }

    //stereo matrix regulator and composite limiter





    //mpx syntheizer

    long double shifter_19 = ((19000.0) / (rate2*4.0))*(2*M_PI);
    long double shifter_38 = shifter_19*2;

    float* synth_19 = malloc(sizeof(float)*mpx_b);
    float* synth_38 = malloc(sizeof(float)*mpx_b);

    float* synth_38_i = synth_38;
    float* synth_19_i = synth_19;
    long double count = 0;
    for(int i = 0;i<mpx_b;i++){
        long double a19 = 0;
        long double a38 = 0;
        for(int i = 0;i<4;i++){
            a19 = a19 + sinl(shifter_19*count);
            a38 = a38 + sinl(shifter_38*count);
            count = count + 1.0;
        }
        *synth_19_i = a19/4.0;
        *synth_38_i = a38/4.0;
        synth_19_i++;
        synth_38_i++;

    }


    if(setup_alsa_pipe(recording, playback, &ch1, &ch2,&rate1, &rate2, rate1)== -1){
        printf("alsa error\n");
        goto exit;
    }else{
        printf("started main thread\n");
    }

    printf("rate1: %d rate2: %d\n",rate1,rate2);


    int mpx_count = 0;
    while(1){

        int status;
        if(!discard_samples)
            status = get_audio(recbuff,i_buffer_size);
        else
            status = get_audio(sample_buff,samp_size);

        if(status <0){
            continue;
        }


        if(discard_samples){
           int samp_size_s = samp_size>>1;
           int scount = 0;
           for(int i = 0;i<i_buffer_size;i = i+2){
                float exact_index = scount*ratio;
                int base1 = (int)exact_index;
                if(base1>=samp_size_s-1)
                    base1 = samp_size_s-1;
                float fraction = exact_index - base1;
                int top = base1+1;
                if(top>=samp_size_s)
                    top = base1;
                int index1 = base1*2;
                int index_e = top*2;
                recbuff[i] = (sample_buff[index1]*(1-fraction)) + fraction*(sample_buff[index_e]);
                recbuff[i+1] = (sample_buff[index1+1]*(1-fraction)) + fraction*(sample_buff[index_e+1]);
                scount++;

           }
        }
        //break the stereo signal into the L+R and L-R buffers
        float* i_mb = midbuff_m;
        float* i_sb = midbuff_s;
        set_gain_control(gc,target,attack,release,noise_th);
        for(int* sp = recbuff;sp<recbuff_end;sp = sp+2){

            float l = ((float)(*sp))*pre_amp;
            float r = ((float)(*(sp+1)))*pre_amp;

	    //DC removal
	    DC_l=DC_l*naDC+l*aDC;
	    DC_r=DC_r*naDC+r*aDC;
	    l=l-DC_l;
	    r=r-DC_r;

            hpv_r = hpv_r*nalpha+r*alpha;
            hpv_l = hpv_l*nalpha+l*alpha;

	    //AGC response frequency vs perceived amplitude flatten
            bhpv_r = bhpv_r*nagc_alpha+r*agc_alpha;
            bhpv_l = bhpv_l*nagc_alpha+l*agc_alpha;
            gain_control(gc,l-bhpv_l,r-bhpv_r);
            
            l = ((l-hpv_l)*nbass_boost+hpv_l*bass_boost)*gc->gain;
            r = ((r-hpv_r)*nbass_boost+hpv_r*bass_boost)*gc->gain;
            float sum = l+r;
            float diff = (l-r);
           
            *i_mb = sum;
            *i_sb = diff;
            i_mb++;
            i_sb++;

        }
        //calculate the i and r FFT coefficients for each
        i_mb = midbuff_m;
        i_sb = midbuff_s;
        float suma;

        for(int i = 0;i<half_b;i++){

            float* amplitude_mono = resamp_pre_process(rsmp, *i_mb,pre_eq);
            //suma = find_amp(amplitude,bins);

            //adjust_eq(eq,amplitude,rsmp->rastoyanee,bins,limit_value,suma,eq_helper,l_release,harmonic_diff);
            //float val = resamp_get_signal(rsmp,eq);


            float* amplitude_stereo = resamp_pre_process(rsmp_st, *i_sb,pre_eq);
            //add them together:
            float* mono_ittr=amplitude_mono;
            for(float* st_ittr=amplitude_stereo;st_ittr<amplitude_stereo+bins;st_ittr++){

                *st_ittr=*st_ittr+*mono_ittr;
                mono_ittr++;
            }
            suma = find_amp(amplitude_stereo,bins);

            adjust_eq(eq_s,amplitude_stereo,rsmp_st->rastoyanee,bins,limit_value*2.0f,suma,eq_helper_s,l_release,l_attack,harmonic_diff);
            float stval = (resamp_get_signal(rsmp_st,eq_s,mlt_ratio)*post_amp)*stereo_ratio;
            //if(stokke)
             // stval=run_Lookahead(stokke,stval,stereo_limit,1.0,stereo_release);



            adjust_eq(eq,amplitude_stereo,rsmp->rastoyanee,bins,limit_value*2.0f,suma,eq_helper,l_release,l_attack,harmonic_diff);
            float val = resamp_get_signal(rsmp,eq,mlt_ratio);

            //if(mono_delay)
            //  val=run_Lookahead_delay(mono_delay,val);

            *i_mb = val*post_amp;
            *i_sb = stval;
            i_mb++;
            i_sb++;

        }
        //sample up to 192khz and add the MPX signals

        int* oi = output;
        i_mb = midbuff_m;
        i_sb = midbuff_s;

        float limit_audio = (1-pilot_amp);
        float pilot_v = pilot_amp*int_value;
        register float p_amp = (pilot_v);
        for(int i = 0;i<half_b;i++){
            register float monod= *i_mb;
            register float stereod = (*i_sb);
            i_mb++;i_sb++;




            //put 8 samples for 192 khz
            for(int i2 = 0;i2<4;i2++){
                register float w38 = synth_38[mpx_count];
                //lag the 19khz to follow the composite clipper
                int pilot_track=mpx_count-composite_lookahead;
                if(pilot_track<0)
                  pilot_track=mpx_b+pilot_track;
                register float w19 = synth_19[pilot_track];
                //oversampling mask, do not make square waves in the frequency domain

                
                register float stereo=0.0f;
                register float mono=0.0f;
                register int loop=mask_index;
                for(int i3=0;i3<4;i3++){
                    stereo=stereo+samp_mask_s[loop]*samp_mask[i3];
                    mono=mono+samp_mask_m[loop]*samp_mask[i3];
                    loop++;
                    if(loop>3)
                      loop=0;
                }
                samp_mask_s[mask_index]=stereod;
                samp_mask_m[mask_index]=monod;
                mask_index++;
                if(mask_index>3)
                  mask_index=0;

                float composite;




                //hard_clip


                float pilot_lag=w19*p_amp;
                //composite clip algorithm, set to 1 for ignoring 38khz
                composite=(w38*stereo+mono);
                composite=run_Lookahead(cmpl,composite,int_value,activate,composite_release);
                for(int i=0;i<filters;i++){ 
                  composite=do_Notch(stproc[i],composite);
                }
                composite=LP_process(anti_alias,composite);
                composite=LP_process(anti_alias1,composite);
                composite=LP_process(anti_alias2,composite);
                composite=LP_process(anti_alias3,composite);
                
                float sample = (composite)*limit_audio;
                sample=sample+pilot_lag;
                if(mpx_anti_alias){
                  sample = aliasing(aa_m,sample);
                  //sample = aliasing(aa_s,sample);
                }

                if(baseband_hpf_en){
                  baseband_hpf=baseband_hpf*(1.0-baseband_alpha)+sample*baseband_alpha;
                  sample=sample-baseband_hpf;
                }

                //float sample = stereo+mono;
                if(c1_MPX)
                    *oi = sample;
                else
                    *oi = 0;
                oi++;
                if(c2_MPX)
                    *oi = sample;
                else
                    *oi = 0;
                oi++;
                mpx_count++;
                if(mpx_count >= mpx_b)
                    mpx_count = 0;
            }
        }
        status = queue_audio(output);



    }

exit:
    for(int i=0;i<filters;i++){
      free(stproc[i]);
    }
    free(stproc);
    free(anti_alias);
    free(anti_alias1);
    free(anti_alias2);
    free(anti_alias3);
    free_resamp(rsmp);
    free_resamp(rsmp_st);

    free(sample_buff);

    free_gain_control(gc);

    if(mpx_anti_alias){
      free_aliasing(aa_m);
      free_aliasing(aa_s);
    }

    free_Lookahead(cmpl);
    free_Lookahead(composite_delay);

    //if(stokke)
     // free_Lookahead(stokke);
   // if(mono_delay)
     // free_Lookahead(mono_delay);

    free(pre_eq);
    free(recbuff);
    free(midbuff_m);
    free(midbuff_s);
    free(output);
    free(synth_19);
    free(synth_38);
    free(l_release);
    free(l_attack);
    alsa_pipe_exit();
}
