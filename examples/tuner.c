/* A hand tuner in 100 lines of plain C: look at a voice once, list its notes, pull every note to the nearest semitone,
   then cut one note in two, move one half as if it were dragged with the mouse and render only the piece that has changed.
   tuner voice.wav out.wav        (WAV: 32-bit float or 16 bit) */
#include "jpitch.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {float* x;int64_t frames;int channels;unsigned rate;} sound;
static double now(void){struct timespec t;timespec_get(&t,TIME_UTC);return t.tv_sec+t.tv_nsec*1e-9;}
static void die(const char* what){fprintf(stderr,"%s\n",what);exit(1);}
static void ok(jpitch_status s){if(s!=JPITCH_OK)die(jpitch_status_text(s));}

static sound load(const char* path){
    sound s={0,0,0,0};FILE* f=fopen(path,"rb");char id[4];unsigned size;unsigned char h[16]={0};
    if(!f||fseek(f,12,SEEK_SET))die("cannot read the file");
    while(fread(id,1,4,f)==4&&fread(&size,4,1,f)==1){
        if(!memcmp(id,"fmt ",4)){if(size<16||fread(h,1,16,f)!=16)break;fseek(f,(long)(size-16+(size&1)),SEEK_CUR);s.channels=h[2];memcpy(&s.rate,h+4,4);}
        else if(!memcmp(id,"data",4)&&s.channels){
            int bytes=h[14]/8;int64_t n=size/bytes;void* raw=malloc(size);
            if((bytes!=4&&bytes!=2)||!raw||fread(raw,1,size,f)!=size)die("only 32-bit float and 16 bit");
            s.frames=n/s.channels;s.x=malloc((size_t)n*sizeof(float));
            for(int64_t i=0;i<n;i++)s.x[i]=bytes==4?((float*)raw)[i]:((short*)raw)[i]/32768.f;
            free(raw);fclose(f);return s;
        }else fseek(f,(long)(size+(size&1)),SEEK_CUR);
    }
    die("not a WAV file");return s;
}
static void save(const char* path,const float* x,int64_t frames,int channels,unsigned rate){
    unsigned data=(unsigned)(frames*channels*4),all=data+36,sixteen=16,speed=rate*channels*4;unsigned short a[4]={3,(unsigned short)channels,(unsigned short)(channels*4),32};
    FILE* f=fopen(path,"wbx");if(!f)die("the output exists or cannot be written");
    fwrite("RIFF",1,4,f);fwrite(&all,4,1,f);fwrite("WAVEfmt ",1,8,f);fwrite(&sixteen,4,1,f);fwrite(a,2,2,f);fwrite(&rate,4,1,f);fwrite(&speed,4,1,f);fwrite(a+2,2,2,f);
    fwrite("data",1,4,f);fwrite(&data,4,1,f);fwrite(x,1,data,f);fclose(f);
}

/* the list of the editor -> curve -> plan */
static jpitch_plan* plan(const jpitch_voice* v,const jpitch_hand_note* e,int64_t n){
    int64_t k=jpitch_hand_curve(v,e,n,0,0,0);jpitch_plan* p=0;if(k<0)die("a wrong list");
    jpitch_point* c=malloc((size_t)(k+1)*sizeof *c);jpitch_hand_curve(v,e,n,0,c,k);
    ok(jpitch_plan_new(v,c,k,0,0,0,0,&p));free(c);return p;
}
static void render(const jpitch_plan* p,int64_t from,int64_t to,float* x,int channels){
    float* out[JPITCH_MAX_CHANNELS];for(int c=0;c<channels;c++)out[c]=x+from*channels+c;
    ok(jpitch_render(p,from,to,out,channels,0));
}

int main(int argc,char** argv){
    if(argc!=3)die("tuner voice.wav out.wav");
    sound s=load(argv[1]);const float* in[JPITCH_MAX_CHANNELS];if(s.channels>JPITCH_MAX_CHANNELS)die("too many channels");
    for(int c=0;c<s.channels;c++)in[c]=s.x+c;

    double t=now();jpitch_voice* v=0;
    ok(jpitch_analyse(in,s.channels,s.frames,s.channels,s.rate,0,0,&v));                    /* once, in a background thread of the editor */
    int64_t n=jpitch_notes(v,0,0);jpitch_note* note=malloc((size_t)(n+1)*sizeof *note);jpitch_notes(v,note,n);
    printf("%.1f s of sound looked at in %.0f ms: %lld notes\n",s.frames/(double)s.rate,1e3*(now()-t),(long long)n);
    if(!n)die("no voice found");

    jpitch_hand_note* e=calloc((size_t)n+1,sizeof *e);                                      /* every note to the nearest semitone, a third of its drift stays; one place more for the cut */
    for(int64_t i=0;i<n;i++){
        ok(jpitch_hand_new(note[i].start,note[i].end,e+i));e[i].shift=jpitch_snap(note[i].centre,0,-1)-note[i].centre;e[i].drift=.3;
        if(i<8)printf("  %7.3f-%.3f s  %+6.0f cents -> %+6.0f\n",note[i].start,note[i].end,note[i].centre,note[i].centre+e[i].shift);
    }
    t=now();jpitch_plan* p=plan(v,e,n);int64_t frames=jpitch_output_frames(p);
    float* y=malloc((size_t)(frames*s.channels)*sizeof *y);render(p,0,frames,y,s.channels);
    printf("everything rendered in %.0f ms\n",1e3*(now()-t));

    int64_t m=n/2;memmove(e+m+1,e+m,(size_t)(n-m)*sizeof *e);n++;                          /* one note cut in the middle, its second half dragged two semitones up */
    e[m].end=e[m+1].start=(e[m].start+e[m].end)/2;e[m].way_out=e[m+1].way_in=JPITCH_NATURAL;e[m+1].shift+=200;
    int64_t from,to;t=now();jpitch_plan* q=plan(v,e,n);
    if(jpitch_plan_changed(p,q,&from,&to)>0)render(q,from,to,y,s.channels);                 /* the time has not changed, so the rest of y stays where it is */
    printf("half a note dragged: %.1f ms, %.2f s of sound made again\n",1e3*(now()-t),(to-from)/(double)s.rate);

    float* whole=malloc((size_t)(frames*s.channels)*sizeof *whole);render(q,0,frames,whole,s.channels);
    printf("the patched result is the whole one: %s\n",memcmp(whole,y,(size_t)(frames*s.channels)*sizeof *y)?"NO":"yes, bit for bit");
    save(argv[2],y,frames,s.channels,s.rate);
    jpitch_plan_free(p);jpitch_plan_free(q);jpitch_voice_free(v);free(whole);free(y);free(e);free(note);free(s.x);return 0;
}
