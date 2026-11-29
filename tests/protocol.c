#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#define _snprintf snprintf
#define wcslen w16len
#define wcscat w16cat
#define wcscpy w16copy
#include "../app.c"

size_t w16len(S p){size_t n=0;while(p[n])n++;return n;}
W *w16copy(W*d,S p){W*r=d;while((*d++=*p++));return r;}
W *w16cat(W*d,S p){w16copy(d+w16len(d),p);return d;}
static int w_equal(S a,S b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static bool contains16(S a,S b){size_t n=w16len(b);for(;*a;a++)if(!memcmp(a,b,n*2))return true;return false;}
static int read_count,auth_error,http_open,local_decodes;
static bool whisper_paths(WhisperPaths *paths){return false;}
static bool whisper_decode(Session *s,const Phrase *p,Buf *text){
    assert(!s->auth&&p->len>=2*BLOCK);
    return cat(text,local_decodes++?" Última fala.\n":"\n Olá!\r\n Mundo. \n");
}
static volatile int closing,ws_sent,done;
static uint64_t clock_ms;
static pthread_t reader;
static pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
static int16_t first_note[CUE_NOTE];
static unsigned cue_count;
static D(*receivefn)(H);
static void *pump(void *arg){receivefn(arg);return NULL;}
H CreateThread(H a,size_t b,D(*fn)(H),H arg,D d,D*e){receivefn=fn;assert(!pthread_create(&reader,0,pump,arg));return (H)7;}
D WaitForSingleObject(H h,D ms){pthread_join(reader,0);return 0;}
void Sleep(D d){usleep(d*100);}
uint64_t GetTickCount64(void){return __atomic_load_n(&clock_ms,__ATOMIC_RELAXED);}
B PlaySoundW(S audio,H instance,D flags){
    const Cue *cue=(const Cue *)audio;
    assert(flags==6&&!memcmp(cue->riff,"RIFF",4)&&!memcmp(cue->format,"WAVEfmt ",8));
    assert(cue->size==sizeof cue->samples&&cue->rate==16000&&cue->channels==1&&cue->bits==16);
    assert(cue->samples[0]==0&&cue->samples[2*CUE_NOTE-1]==0);
    assert(memcmp(cue->samples,cue->samples+CUE_NOTE,sizeof first_note));
    if(cue_count++==0)memcpy(first_note,cue->samples,sizeof first_note);
    else assert(!memcmp(first_note,cue->samples+CUE_NOTE,sizeof first_note));
    return true;
}
B CloseHandle(H h){return true;}
void EnterCriticalSection(LOCK *l){assert(!pthread_mutex_lock(&mutex));}
void LeaveCriticalSection(LOCK *l){assert(!pthread_mutex_unlock(&mutex));}
H WinHttpOpen(S a,D b,S c,S d,D e){http_open++;return (H)1;}
B WinHttpSetTimeouts(H h,int a,int b,int c,int d){return true;}
H WinHttpConnect(H h,S host,U port,D f){assert(w_equal(host,L"api.elevenlabs.io")&&port==443);return (H)2;}
H WinHttpOpenRequest(H h,S verb,S path,S a,S b,S*c,D flags){
    assert(flags==0x800000&&w_equal(verb,L"GET"));
    assert(contains16(path,L"model_id=scribe_v3_live")&&contains16(path,L"commit_strategy=vad"));
    assert(contains16(path,L"vad_silence_threshold_secs=1.5")&&!contains16(path,L"language_code"));
    assert(contains16(path,L"no_verbatim=true"));
    return (H)3;
}
B WinHttpSetOption(H h,D opt,void*p,D n){return true;}
B WinHttpSendRequest(H h,S headers,D hn,void*body,D len,D total,UP c){
    assert(h==(H)3&&contains16(headers,L"xi-api-key: unit-test")&&!len&&!total);return true;
}
B WinHttpReceiveResponse(H h,H r){return true;}
B WinHttpQueryHeaders(H h,D f,S s,void*out,D*n,D*i){*(D*)out=auth_error?401:101;return true;}
H WinHttpWebSocketCompleteUpgrade(H h,UP b){return (H)5;}
B WinHttpCloseHandle(H h){return true;}
D WinHttpWebSocketShutdown(H h,U c,void*b,D n){atomic_set(&closing,1);return 0;}
B CryptBinaryToStringA(const unsigned char*data,D n,D flags,char*out,D*size){
    assert(n==BLOCK&&flags==0x40000001);
    unsigned char expected=atomic_read(&ws_sent)<2?0x34:0;
    for(D i=0;i<n;i++)assert(data[i]==expected);
    if(out)memcpy(out,"QQ==",5);
    *size=5;return true;
}
D WinHttpWebSocketSend(H h,int type,void *p,D len){
    assert(type==2&&strstr(p,"\"sample_rate\":16000")&&!strstr(p,"\"commit\""));
    atomic_set(&ws_sent,atomic_read(&ws_sent)+1);return 0;
}
D WinHttpWebSocketReceive(H h,void *buf,D len,D*n,int*type){
    struct {int after;const char*msg;} events[]={
        {0,"{\"message_type\":\"session_started\"}"},
        {1,"{\"message_type\":\"partial_transcript\",\"text\":\"rascunho\"}"},
        {1,"{\"message_type\":\"committed_transcript\",\"text\":\"  Olá!  \"}"},
        {2,"{\"message_type\":\"committed_transcript\",\"text\":\"  \"}"},
        {2,"{\"message_type\":\"committed_transcript\",\"text\":\"Ainda ouvindo.\"}"},
        {2+TAIL_BLOCKS,"{\"message_type\":\"committed_transcript\",\"text\":\"Última fala.\"}"},
    };
    if(read_count==(int)(sizeof events/sizeof *events)){
        while(!atomic_read(&closing))usleep(100);*type=4;*n=0;return 0;
    }
    while(atomic_read(&ws_sent)<events[read_count].after)usleep(100);
    const char*msg=events[read_count++].msg;*n=strlen(msg);*type=2;memcpy(buf,msg,*n);return 0;
}
B PostMessageW(H h,D m,UP w,IP l){assert(m==EV_DONE);atomic_set(&done,1);return true;}
static void *listen(void *s){transcribe(s);return NULL;}
static void expect_segment(Session*s,const char*expected){
    for(int i=0;i<2000;i++){
        Buf text=take_segments(s);
        if(text.n){assert(!strcmp(text.data,expected));drop(&text);return;}
        drop(&text);usleep(1000);
    }
    assert(!"expected committed text");
}
int main(void){
    Shortcut k;assert(parse_shortcut(L"Ctrl+Alt+F8",&k)&&k.mods==3&&k.key==0x77);
    char lang[8];double probability=0;
    assert(parse_language("whisper_full: auto-detected language: pt (p = 0.98)\n",lang,sizeof lang,&probability));
    assert(!strcmp(lang,"pt")&&probability>0.9&&probability<1.0);
    assert(parse_language("auto-detected language: en\n",lang,sizeof lang,&probability)&&!strcmp(lang,"en")&&probability==0);
    assert(!parse_language("lang = auto, task = transcribe",lang,sizeof lang,&probability));
    assert(parse_shortcut(L"Win + Shift + Space",&k)&&k.mods==12&&k.key==32);
    assert(!parse_shortcut(L"Alt+F12",&k)&&!parse_shortcut(L"Ctrl+A+B",&k)&&!parse_shortcut(L"A",&k));
    Buf b={0};assert(field("{\"words\":[{\"text\":\"wrong\"}],\"text\":\"ol\\u00e1 \\ud83c\\udf0e\"}","text",&b));
    assert(!strcmp(b.data,"olá 🌎"));drop(&b);
    Session s={0};s.auth=L"xi-api-key: unit-test\r\n";
    pthread_t worker;assert(!pthread_create(&worker,0,listen,&s));
    char pcm[BLOCK];memset(pcm,0x34,sizeof pcm);
    add_audio(&s,pcm,BLOCK);expect_segment(&s,"Olá!");assert(!atomic_read(&done));
    add_audio(&s,pcm,BLOCK);expect_segment(&s,"Ainda ouvindo.");assert(!atomic_read(&done));
    EnterCriticalSection(&s.lock);s.stop=true;LeaveCriticalSection(&s.lock);
    assert(!pthread_join(worker,0));
    assert(s.success&&atomic_read(&done)&&atomic_read(&ws_sent)==2+TAIL_BLOCKS);
    expect_segment(&s,"Última fala.");
    Session idle={0};idle.last_speech=1;
    __atomic_store_n(&clock_ms,IDLE_MS,__ATOMIC_RELAXED);assert(!inactive(&idle));
    __atomic_store_n(&clock_ms,IDLE_MS+1,__ATOMIC_RELAXED);assert(inactive(&idle));
    idle.idle_stop=true;add_audio(&idle,pcm,BLOCK);
    int sent=atomic_read(&ws_sent);assert(push_live(&idle)&&atomic_read(&ws_sent)==sent);
    free(idle.head);
    Session rejected={0};rejected.auth=s.auth;auth_error=1;atomic_set(&done,0);
    transcribe(&rejected);
    assert(!rejected.success&&atomic_read(&done)&&strstr(rejected.error,"HTTP 401"));
    Session offline={0};offline.local=calloc(1,sizeof *offline.local);assert(offline.local);
    offline.local->gate.noise=60;offline.last_speech=GetTickCount64();
    char silence[BLOCK]={0};
    for(int i=0;i<10;i++)add_audio(&offline,silence,BLOCK);
    assert(offline.local->queued==0);
    add_audio(&offline,pcm,BLOCK);add_audio(&offline,pcm,BLOCK);
    for(int i=0;i<LOCAL_PAUSE-1;i++)add_audio(&offline,silence,BLOCK);
    assert(offline.local->queued==0);
    add_audio(&offline,silence,BLOCK);assert(offline.local->queued==1);
    assert(offline.local->head->len==(LOCAL_LEAD+LOCAL_PAD)*BLOCK);
    int before=http_open;atomic_set(&done,0);
    assert(!pthread_create(&worker,0,listen,&offline));
    expect_segment(&offline,"Olá! Mundo.");assert(!atomic_read(&done));
    add_audio(&offline,pcm,BLOCK);add_audio(&offline,pcm,BLOCK);
    EnterCriticalSection(&offline.lock);
    queue_phrase(&offline,gate_flush(&offline.local->gate));offline.stop=true;
    LeaveCriticalSection(&offline.lock);
    assert(!pthread_join(worker,0));
    expect_segment(&offline,"Última fala.");assert(offline.success&&atomic_read(&done)&&before==http_open);
    free(offline.local);
    play_cue(true);play_cue(false);assert(cue_count==2);
    puts("Passed cloud protocol and key rejection, local segmentation and continuous transcription without HTTP, idle cutoff, and cues.");
}
