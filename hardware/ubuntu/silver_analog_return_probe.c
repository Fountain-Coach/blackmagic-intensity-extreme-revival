/* Silver Mac: physical analog 1000 Hz return witness.
   Explicitly bounded playback (L only, 2s, -27 dBFS nominal), 6s ALSA capture.
   Samples used solely for RMS/1000 Hz amplitude accumulated in volatile RAM.
   Raw PCM not written to disk, console or network.
   Must be wrapped by guarded mixer script: JACK_CONNECTED + RESTORE.
*/
#define _POSIX_C_SOURCE 200809L
#include <alsa/asoundlib.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define RATE 48000
#define DURATION_SEC 6
#define OUTPUT_SEC 2
#define TONE_FREQ 1000
#define PI 3.14159265358979323846
struct Result {
  uint64_t frames_sent;
  int err;
  int output_channel;
};
static double now(void) { struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9; }
static void *play_tone(void *raw) {
  struct Result *r=(struct Result*)raw;
  /* Playback is started only after one second of input baseline. */
  struct timespec delay={1,0};
  nanosleep(&delay,NULL);
  snd_pcm_t *out=NULL;
  int e=snd_pcm_open(&out,"hw:1,0",SND_PCM_STREAM_PLAYBACK,0);
  if(e<0){r->err=e;return NULL;}
  e=snd_pcm_set_params(out,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,2,RATE,1,30000);
  if(e<0){r->err=e;snd_pcm_close(out);return NULL;}
  int16_t block[256*2];
  const uint64_t total=(uint64_t)RATE*OUTPUT_SEC;
  for(uint64_t j=0;j<total;) {
    unsigned nf=(total-j)>256?256:(unsigned)(total-j);
    for(unsigned i=0;i<nf;i++){
      uint64_t n=j+i;
      double fade=1.;
      if(n<2400)fade=(double)n/2400.;
      if(total-n<2400)fade=fmin(fade,(double)(total-n)/2400.);
      double val=1500.0*fade*sin((2.*PI*TONE_FREQ*n)/RATE);
      block[2*i]=(r->output_channel==0)?(int16_t)lrint(val):0;
      block[2*i+1]=(r->output_channel==1)?(int16_t)lrint(val):0;
    }
    unsigned offset=0;
    while(offset<nf) {
      snd_pcm_sframes_t written=snd_pcm_writei(out,block+2*offset,nf-offset);
      if(written<0){r->err=(int)written;goto done;}
      if(written==0){r->err=-EIO;goto done;}
      offset+=(unsigned)written;
      r->frames_sent+=(unsigned)written;
    }
    j+=nf;
  }
done:
  snd_pcm_drain(out);
  snd_pcm_close(out);
  return NULL;
}
struct Statistics {
  uint64_t n, peak, clipped;
  double sum, squares, sin1k, cos1k;
};
static void report(const struct Statistics *s,int second,int channel){
  double dc=s->n?s->sum/s->n:0.;
  double rms=s->n?sqrt(fmax(0,s->squares/s->n-dc*dc)):0.;
  double amp=s->n?2.*hypot(s->sin1k,s->cos1k)/s->n:0.;
  printf("window=%d channel=%d n=%llu rms_dbfs=%.3f tone_1000hz_dbfs=%.3f tone_amp_pcm=%.4f peak=%llu clipped=%llu\n",second,channel,
     (unsigned long long)s->n,
     rms>0?20*log10(rms/32768.):-999.,
     amp>0?20*log10(amp/32768.):-999.,
     amp,(unsigned long long)s->peak,(unsigned long long)s->clipped);
}
int main(int argc,char **argv){
  int channel=(argc==2 && !strcmp(argv[1],"right"))?1:0;
  if(argc>2 || (argc==2 && strcmp(argv[1],"right") && strcmp(argv[1],"left"))){fprintf(stderr,"usage: %s left|right\n",argv[0]);return 1;}
  snd_pcm_t *cap=NULL;
  int e=snd_pcm_open(&cap,"hw:1,0",SND_PCM_STREAM_CAPTURE,0);
  if(e<0){fprintf(stderr,"stage=open_capture err=%s\n",snd_strerror(e));return 2;}
  e=snd_pcm_set_params(cap,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,2,RATE,1,30000);
  if(e<0){fprintf(stderr,"stage=set_capture_params err=%s\n",snd_strerror(e));snd_pcm_close(cap);return 3;}
  e=snd_pcm_prepare(cap);
  if(e<0){fprintf(stderr,"stage=prepare_capture err=%s\n",snd_strerror(e));snd_pcm_close(cap);return 4;}
  e=snd_pcm_start(cap);
  if(e<0){fprintf(stderr,"stage=start_capture err=%s\n",snd_strerror(e));snd_pcm_close(cap);return 5;}
  struct Result result={0,0,channel};
  pthread_t play;
  double start=now();
  e=pthread_create(&play,NULL,play_tone,&result);
  if(e){fprintf(stderr,"stage=play_thread_create err=%d\n",e);snd_pcm_drop(cap);snd_pcm_close(cap);return 6;}
  int16_t buffer[512*2];
  struct Statistics stats[DURATION_SEC][2]={0};
  uint64_t received=0,failures=0;
  while(received<RATE*DURATION_SEC){
    snd_pcm_sframes_t got=snd_pcm_readi(cap,buffer,512);
    if(got<0){fprintf(stderr,"stage=capture_read err=%s\n",snd_strerror((int)got));failures++;break;}
    if(got==0){fprintf(stderr,"stage=zero_capture_frames\n");failures++;break;}
    for(snd_pcm_sframes_t i=0;i<got && received<RATE*DURATION_SEC;i++){
      unsigned second=(unsigned)(received/RATE);
      double phi=2.*PI*TONE_FREQ*(received%48)/RATE;
      double sn=sin(phi),cs=cos(phi);
      for(int c=0;c<2;c++){
        struct Statistics *s=&stats[second][c];
        int sample=buffer[2*i+c],absolute=sample<0?-sample:sample;
        s->n++;
        s->sum+=sample;
        s->squares+=(double)sample*sample;
        s->sin1k+=sample*sn;
        s->cos1k+=sample*cs;
        if((uint64_t)absolute>s->peak)s->peak=(uint64_t)absolute;
        if(absolute>=32767)s->clipped++;
      }
      received++;
    }
  }
  snd_pcm_drop(cap);
  snd_pcm_close(cap);
  pthread_join(play,NULL);
  double elapsed=now()-start;
  printf("test=bounded_real_alsa_analog_return source=Cirrus_CS4206 data=aggregate_only pcm_saved_bytes=0 output_device=hw:1,0 input_device=hw:1,0 output_channel=%s\n",channel==0?"left":"right");
  printf("rate=%d output_tone_hz=%d output_nominal_peak_pcm=1500 output_seconds=%d capture_seconds=%d capture_frames=%llu output_frames=%llu wall_seconds=%.3f capture_read_errors=%llu playback_error=%d\n",RATE,TONE_FREQ,OUTPUT_SEC,DURATION_SEC,(unsigned long long)received,(unsigned long long)result.frames_sent,elapsed,(unsigned long long)failures,result.err);
  for(unsigned second=0;second<DURATION_SEC;second++)
    for(int channel=0;channel<2;channel++)
      report(&stats[second][channel],(int)second,channel);
  if(received<RATE*DURATION_SEC || result.err || result.frames_sent<RATE*OUTPUT_SEC) {
    puts("status=TRANSPORT_INCOMPLETE");
    return 7;
  }
  int candidates=0;
  for(int c=0;c<2;c++){
    double baseline=2.*hypot(stats[0][c].sin1k,stats[0][c].cos1k)/stats[0][c].n;
    double during=2.*hypot(stats[2][c].sin1k,stats[2][c].cos1k)/stats[2][c].n;
    double off=2.*hypot(stats[4][c].sin1k,stats[4][c].cos1k)/stats[4][c].n;
    double max_off=fmax(baseline,off);
    int detected=during>0.5 && during>8.*max_off;
    printf("input_channel=%s baseline_1000hz_amp_pcm=%.4f during_1000hz_amp_pcm=%.4f after_1000hz_amp_pcm=%.4f detected=%d\n",c==0?"left":"right",baseline,during,off,detected);
    candidates+=detected;
  }
  if(candidates)puts("status=RETURN_CANDIDATE_ONLY_NEEDS_SIGNAL_PATH_AND_REPEAT");
  else puts("status=NO_MEASURABLE_RETURN_NO_AUDIO_FIDELITY_CLAIM");
  return 0;
}
