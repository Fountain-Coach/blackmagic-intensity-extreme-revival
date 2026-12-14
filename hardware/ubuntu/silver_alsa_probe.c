/* Silver Mac ALSA acceptance probe.
   Measures only aggregate PCM levels in RAM; never stores or sends audio.
   No playback, mixer, volume, driver, hardware or device routing changes.
   Build: cc -std=c11 -O2 -Wall -Wextra -o alsa_probe alsa_probe.c -lasound -lm
   Run: alsa_probe hw:0,0 probe | alsa_probe hw:0,0 capture 3
 */
#define _POSIX_C_SOURCE 200809L
#include <alsa/asoundlib.h>
#include <alloca.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <time.h>
#include <errno.h>
#include <string.h>
static double tm(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
static int bad(const char *s,int e){fprintf(stderr,"stage=%s status=error detail=%s\n",s,snd_strerror(e));return 2;}
static int probe(const char *name,int playback){
 snd_pcm_t *p=NULL;int e=snd_pcm_open(&p,name,playback?SND_PCM_STREAM_PLAYBACK:SND_PCM_STREAM_CAPTURE,SND_PCM_NONBLOCK);if(e<0)return bad("open",e);
 snd_pcm_hw_params_t *h;snd_pcm_hw_params_alloca(&h);e=snd_pcm_hw_params_any(p,h);if(e<0){snd_pcm_close(p);return bad("any",e);}
 const snd_pcm_format_t f[]={SND_PCM_FORMAT_S16_LE,SND_PCM_FORMAT_S24_3LE,SND_PCM_FORMAT_S24_LE,SND_PCM_FORMAT_S32_LE};
 const unsigned int r[]={44100,48000,88200,96000,176400,192000};
 printf("device=%s mode=probe direction=%s source=PHYSICAL_ALSA_INTERFACE\n",name,playback?"playback":"capture");
 for(unsigned i=0;i<sizeof(f)/sizeof(*f);i++) if(!snd_pcm_hw_params_test_format(p,h,f[i])){
  printf("format=%s rates=",snd_pcm_format_name(f[i]));
  for(unsigned j=0;j<sizeof(r)/sizeof(*r);j++)if(!snd_pcm_hw_params_test_rate(p,h,r[j],0))printf("%u,",r[j]);
  putchar('\n');
 }
 unsigned int min=0,max=0;snd_pcm_hw_params_get_channels_min(h,&min);snd_pcm_hw_params_get_channels_max(h,&max);
 printf("channels_min=%u channels_max=%u\n",min,max);snd_pcm_close(p);return 0;
}
static int capture(const char *name,double seconds,unsigned rate){
 snd_pcm_t *p=NULL;int e=snd_pcm_open(&p,name,SND_PCM_STREAM_CAPTURE,SND_PCM_NONBLOCK);if(e<0)return bad("open",e);
 snd_pcm_hw_params_t *h;snd_pcm_hw_params_alloca(&h);
 if((e=snd_pcm_hw_params_any(p,h))<0)return bad("params_any",e);
 if((e=snd_pcm_hw_params_set_access(p,h,SND_PCM_ACCESS_RW_INTERLEAVED))<0)return bad("access",e);
 if((e=snd_pcm_hw_params_set_format(p,h,SND_PCM_FORMAT_S16_LE))<0)return bad("format",e);
 if((e=snd_pcm_hw_params_set_channels(p,h,2))<0)return bad("channels",e);
 if((e=snd_pcm_hw_params_set_rate(p,h,rate,0))<0)return bad("rate",e);
 snd_pcm_uframes_t period=256,buffer=1024;
 snd_pcm_hw_params_set_period_size_near(p,h,&period,0);
 snd_pcm_hw_params_set_buffer_size_near(p,h,&buffer);
 if((e=snd_pcm_hw_params(p,h))<0)return bad("hardware_config",e);
 snd_pcm_hw_params_get_period_size(h,&period,0);
 snd_pcm_hw_params_get_buffer_size(h,&buffer);
 if((e=snd_pcm_prepare(p))<0)return bad("prepare",e);
 if((e=snd_pcm_start(p))<0)return bad("capture_start",e);
 int16_t samples[4096];double sums[2]={0,0},sq[2]={0,0};
 uint64_t n=0,xruns=0,timeouts=0,peaks[2]={0,0},clip[2]={0,0},zeros[2]={0,0};
 double t0=tm();
 while(tm()-t0<seconds){
  int w=snd_pcm_wait(p,600);if(!w){timeouts++;continue;}
  if(w<0){if(w==-EPIPE||w==-ESTRPIPE){xruns++;snd_pcm_prepare(p);snd_pcm_start(p);continue;}fprintf(stderr,"stage=wait status=error detail=%s\n",snd_strerror(w));break;}
  snd_pcm_sframes_t got=snd_pcm_readi(p,samples,2048);
  if(got==-EAGAIN)continue;
  if(got==-EPIPE||got==-ESTRPIPE){xruns++;snd_pcm_prepare(p);snd_pcm_start(p);continue;}
  if(got<0){fprintf(stderr,"stage=read status=error detail=%s\n",snd_strerror((int)got));break;}
  for(snd_pcm_sframes_t i=0;i<got;i++)for(int c=0;c<2;c++){
    int v=samples[i*2+c],a=v<0?-v:v;
    sums[c]+=v;sq[c]+=(double)v*v;
    if((uint64_t)a>peaks[c])peaks[c]=a;
    if(a>=32767)clip[c]++;
    if(v==0)zeros[c]++;
  }
  n+=got;
 }
 double elapsed=tm()-t0;snd_pcm_drop(p);snd_pcm_close(p);
 printf("device=%s mode=capture rate=%u channels=2 pcm=S16_LE elapsed_s=%.3f sampled_frames=%llu effective_frames_per_s=%.1f xruns=%llu wait_timeouts=%llu period_frames=%lu buffer_frames=%lu stored_audio_bytes=0\n",
 name,rate,elapsed,(unsigned long long)n,n/elapsed,(unsigned long long)xruns,(unsigned long long)timeouts,(unsigned long)period,(unsigned long)buffer);
 for(int c=0;c<2;c++){
  double dc=n?sums[c]/n:0,rms=n?sqrt(fmax(0,sq[c]/n-dc*dc)):0;
  printf("channel=%d rms_dbfs=%.3f dc_counts=%.3f peak_counts=%llu clipped=%llu zero=%llu\n",c,rms>0?20*log10(rms/32768):-999.,dc,(unsigned long long)peaks[c],(unsigned long long)clip[c],(unsigned long long)zeros[c]);
 }
 printf("status=%s\n",n>0?(xruns||timeouts?"partial_capture":"sample_capture_observed"):"no_samples_received");
 return n>0?0:3;
}
int main(int argc,char **argv){
 if(argc<3){fprintf(stderr,"usage: %s hw:CARD,DEV probe|capture [seconds]\n",argv[0]);return 1;}
 if(!strcmp(argv[2],"probe"))return probe(argv[1],0);
 if(!strcmp(argv[2],"playprobe"))return probe(argv[1],1);
 if(!strcmp(argv[2],"capture")){double n=argc>3?atof(argv[3]):3.;unsigned rate=argc>4?(unsigned)strtoul(argv[4],NULL,10):48000;if(n<.2||n>60.||!(rate==44100||rate==48000||rate==96000||rate==192000))return 1;return capture(argv[1],n,rate);}
 return 1;
}
