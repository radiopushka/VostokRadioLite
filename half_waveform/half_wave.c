#include "lookahead.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

struct HalfCos* init_HalfCos(int size,float limit){
  if(size < 1)
    return NULL;
  size=size*4;

  struct HalfCos* strt = malloc(sizeof(struct HalfCos));
  
  //init
  strt->buff_size=size;
  strt->l_index=0;
  strt->ring_buffer=malloc(sizeof(float)*size);
  strt->out_buffer=malloc(sizeof(float)*size);
  strt->o_index=0;

    //create buffer
  memset(strt->ring_buffer,0,sizeof(float)*size);
  memset(strt->out_buffer,0,sizeof(float)*size);
  
  
  return strt;
}
void run_WaveAlg(float* clipped, float* notclipped,int size,float limit,float pre_limit){

  int quarter_spot=size>>2;
  //first find the point of maximum error in the waveform to come
  float* nclipped_i=notclipped+quarter_spot;
  float errorm=0.0;
  int error_index=0;
  int count=0;
  for(float* clipped_i=clipped+quarter_spot;clipped_i<clipped+size;clipped_i++;nclipped_i++){
      float error=fabsf(*clipped_i-*nclipped_i);
      if(error > errorm){
        errorm=error;
        error_index=clipped_i-clipp:wq
      :ed;
      }
  }
  
}
float run_HalfCos(struct HalfCos* obj,float input,float limit,float pre_limit){
  //pull out the current sample
  int index_tracking=obj->l_index;
  int index_tracking2=obj->o_index;
  int bsize=obj->buff_size;


  

   //place our value at the start of the buffer, increment,check overflow;
  obj->ring_buffer[index_tracking]=input;
  float rval=obj->out_buffer[index_tracking2];
  index_tracking++;
  index_tracking2++;
  //if overflow, copy to the output buffer
  if(index_tracking>=bsize){
      index_tracking=bsize>>1;
      for(int i=0;i<bsize;i++){
        //clip
        float val=obj->ring_buffer[i];
        if(val > pre_limit)
          val=pre_limit;
        if(val < -pre_limit)
          val = -pre_limit;
        obj->out_buffer[i]=val;
      }
    //run the algorithm
    //difference between the clipped and not clipped compressed and added on top
    //result comes out on out_buffer

    run_WaveAlg(obj->out_buffer,obj->ring_buffer,bsize,limit,pre_limit);



    //shift upper section
    memcpy(obj->ring_buffer,obj->ring_buffer+index_tracking,sizeof(float)*index_tracking);
    index_tracking2=index_tracking>>1;
      
  }

  obj->l_index=index_tracking;
  obj->in_clip=obj->in_clip;
 
  //scale the sample

  if(index_tracking2>=bsize)
    index_tracking2=0;
  obj->o_index=index_tracking2;
  //clip
  if(rval > limit)
    rval=limit;
  if(rval < -limit)
    rval=-limit;
  return rval;


}
float run_HalfCos_delay(struct HalfCos* obj,float input){
  //pull out the current sample
  int index_tracking=obj->l_index;
  int index_tracking2=obj->o_index;
  int bsize=obj->buff_size;


  

   //place our value at the start of the buffer, increment,check overflow;
  obj->ring_buffer[index_tracking]=input;
  float rval=obj->out_buffer[index_tracking2];
  index_tracking++;
  index_tracking2++;
  //if overflow, copy to the output buffer
  if(index_tracking>=bsize){
      index_tracking=bsize>>1;
      for(int i=0;i<bsize;i++){
        //clip
        float val=obj->ring_buffer[i];
        obj->out_buffer[i]=val;
      }


    //shift upper section
    memcpy(obj->ring_buffer,obj->ring_buffer+index_tracking,sizeof(float)*index_tracking);
    index_tracking2=index_tracking>>1;
      
  }

  obj->l_index=index_tracking;
  obj->in_clip=obj->in_clip;
 

  if(index_tracking2>=bsize)
    index_tracking2=0;
  obj->o_index=index_tracking2;
  return rval;


}


void free_HalfCos(struct HalfCos* obj){
  free(obj->ring_buffer);
  free(obj->out_buffer);
  free(obj);
}
