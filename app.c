#include "win.h"
#include "core.h"
#include <math.h>
#define EV_DONE 0x8012
#define ESC_ID 200
#define RATE 16000
#define BLOCK 3200
#define NBUF 12
#define TAIL_BLOCKS 20  // 2 seconds for the 1.5 s server VAD.
#define TAIL_WAIT_MS 2500
#define IDLE_MS 5000
#define CREDNAME L"ElevenLabs Live Dictation"
#include "local_gate.h"
static H mainwin,keybox,shortcutbox,savebtn,statusbox,instance,font,overlay,enginebox,languagebox;
static bool use_local,quit_requested;
static W language[8]=L"auto";
static Shortcut shortcut={0x77,3};static int hotid=101;static bool registered;
static W *apiKey;static W shortname[90]=L"Ctrl+Alt+F8";
static const W *readytext=L"Ready. Use your shortcut from any text field.";
static void status(S s){SetWindowTextW(statusbox,s);}
static void alert(S s){MessageBoxW(mainwin,s,APP,0x30);}
static W *wide(const char*s){if(!s)s="";int n=MultiByteToWideChar(65001,0,s,-1,NULL,0);
    W*w=calloc((size_t)n+1,2);if(w&&n)MultiByteToWideChar(65001,0,s,-1,w,n);return w;}
static W* dupw(S s){size_t n=(wcslen(s)+1)*2;W*r=malloc(n);if(r)memcpy(r,s,n);return r;}
static void wipe_key(W *p){if(p){volatile W *v=p;while(*v){*v++=0;}free(p);}}
static FOCUS focus(void){FOCUS f={0};f.cbSize=sizeof f;GetGUIThreadInfo(0,&f);return f;}
static H control(H parent,S cls,S text,D style,int x,int y,int w,int h,int id){
    H c=CreateWindowExW(0,cls,text,(UI)|style,x,y,w,h,parent,(H)(UP)id,instance,0);
    SendMessageW(c,0x30,(UP)font,1);return c;}
static bool local_selected(void){return SendMessageW(enginebox,0x147,0,0)==1;} // CB_GETCURSEL
static int language_index(void){return SendMessageW(languagebox,0x147,0,0);}
static void settings_enabled(bool yes){
    EnableWindow(keybox,yes&&!local_selected());EnableWindow(enginebox,yes);
    EnableWindow(languagebox,yes&&local_selected());
    EnableWindow(shortcutbox,yes);EnableWindow(savebtn,yes);
}
static void loadsettings(void){
    W pref[92]={0}; D n=sizeof pref; Shortcut candidate;
    // 0 or legacy second-pass flag 1 still mean Live; 2 selects local Whisper.
    if (!RegGetValueW(HKCU,CFG,L"Preferences",8,0,pref,&n) && n>=6 && n<=sizeof pref-2 &&
        !(n%2) && pref[n/2-1]==0 && pref[0]<=2 && parse_shortcut(pref+1,&candidate)) {
        shortcut=candidate;wcscpy(shortname,pref+1);use_local=pref[0]==2;
    }
    // Separate value so the existing Preferences layout stays compatible.
    D choice=0,choice_size=sizeof choice;
    if(!RegGetValueW(HKCU,CFG,L"Language",0x10,0,&choice,&choice_size)&&choice<=2){
        const W *codes[]={L"auto",L"pt",L"en"};wcscpy(language,codes[choice]);
    }
    CRED *c=NULL;if(CredReadW(CREDNAME,1,0,&c)){
        if(c->CredentialBlobSize&&c->CredentialBlobSize<600){char *s=calloc(c->CredentialBlobSize+1,1);if(s){memcpy(s,c->CredentialBlob,c->CredentialBlobSize);apiKey=wide(s);
            volatile char*p=s;for(D i=0;i<c->CredentialBlobSize;i++)p[i]=0;free(s);}}CredFree(c);}
}
static void savesettings(void){
    W key[600]={0},name[90];GetWindowTextW(shortcutbox,name,90);Shortcut next;
    if(!parse_shortcut(name,&next)){alert(L"Use Ctrl, Alt, Shift, or Win plus a letter, digit, Space, or F-key. For example, Ctrl+Shift+Space. Windows reserves F12.");return;}
    bool local=local_selected();
    D lang=(D)language_index();
    if(!local)GetWindowTextW(keybox,key,600);
    for (W *k=key; *k; ++k) {
        if (*k<=32 || *k>=127) {alert(L"Paste the API key without spaces or line breaks.");return;}
    }
    if(!local&&!*key&&(!apiKey||!*apiKey)){alert(L"Enter your ElevenLabs API key.");return;}
    int newid=hotid==101?102:101;
    bool change=!registered||next.mods!=shortcut.mods||next.key!=shortcut.key;
    if(change&&!RegisterHotKey(mainwin,newid,0x4000|next.mods,next.key)){
        alert(L"That shortcut is unavailable. Choose another combination.");return;}
    W *replacement=0;
    if(*key){char blob[2400];int len=WideCharToMultiByte(65001,0,key,-1,blob,sizeof blob,0,0);
        CRED c={0};c.Type=1;c.TargetName=(W*)CREDNAME;c.UserName=L"ElevenLabs";c.Persist=2;c.CredentialBlob=(unsigned char*)blob;c.CredentialBlobSize=len?len-1:0;
        replacement=dupw(key);bool ok=len&&replacement&&CredWriteW(&c,0);
        volatile char*v=blob;for(size_t i=0;i<sizeof blob;i++)v[i]=0;
        volatile W*q=key;for(size_t i=0;i<600;i++)q[i]=0;
        if(!ok){wipe_key(replacement);if(change)UnregisterHotKey(mainwin,newid);alert(L"Windows could not save the API key.");return;}
        wipe_key(apiKey);apiKey=replacement;SetWindowTextW(keybox,L"");}
    REGHANDLE reg=0;bool ok=!RegCreateKeyExW(HKCU,CFG,0,0,0,2,0,&reg,0);
    if(ok){
        W pref[92]={local?2:0};wcscpy(pref+1,name);
        ok=!RegSetValueExW(reg,L"Preferences",0,3,(const unsigned char*)pref,(wcslen(name)+2)*sizeof(W));
        ok=ok&&!RegSetValueExW(reg,L"Language",0,4,(const unsigned char*)&lang,4);
        RegCloseKey(reg);
    }
    if(!ok){if(change)UnregisterHotKey(mainwin,newid);alert(L"Windows could not save your preferences.");return;}
    if(change){if(registered)UnregisterHotKey(mainwin,hotid);hotid=newid;registered=true;}
    const W *codes[]={L"auto",L"pt",L"en"};
    shortcut=next;wcscpy(shortname,name);use_local=local;wcscpy(language,codes[lang]);
    status(L"Settings saved. You can minimize this window.");
}
enum { CUE_RATE=16000, CUE_NOTE=880, CUE_FADE=96 };
typedef struct {
    char riff[4];uint32_t riff_size;char format[8];uint32_t fmt_size;uint16_t pcm,channels;
    uint32_t rate,bytes_per_second;uint16_t align,bits;char data[4];uint32_t size;
    int16_t samples[2*CUE_NOTE];
} Cue;
_Static_assert(offsetof(Cue,samples)==44,"PCM WAV header layout");
static void play_cue(bool start){
    Cue cue={"RIFF",36+4*CUE_NOTE,"WAVEfmt ",16,1,1,CUE_RATE,2*CUE_RATE,2,16,"data",4*CUE_NOTE,{0}};
    const int frequencies[2]={start?620:880,start?880:620};
    for(int note=0;note<2;note++){
        double step=6.283185307179586*frequencies[note]/CUE_RATE;
        for(int i=0;i<CUE_NOTE;i++){
            int edge=i<CUE_NOTE/2?i:CUE_NOTE-1-i;
            double gain=edge<CUE_FADE?(double)edge/CUE_FADE:1.0;
            cue.samples[note*CUE_NOTE+i]=(int16_t)(4300*gain*sin(step*i));
        }
    }
    PlaySoundW((S)&cue,0,0x0004|0x0002);  // SND_MEMORY | SND_NODEFAULT, synchronous.
}
static void show_overlay(void){
    MONITOR m={.cbSize=sizeof m};m.rcWork=(RECT){0,0,1000,700};
    GetMonitorInfoW(MonitorFromWindow(GetForegroundWindow(),2),&m);
    int x=m.rcWork.left+(m.rcWork.right-m.rcWork.left-140)/2;
    overlay=CreateWindowExW(0x08000000|0x80|0x8|0x80000|0x20,L"STATIC",L"●  Recording",
        0x80800201,x,m.rcWork.top+40,140,36,0,0,instance,0);
    if(overlay){SendMessageW(overlay,0x30,(UP)font,0);
        SetLayeredWindowAttributes(overlay,0,255,2);ShowWindow(overlay,4);}
}
static void hide_overlay(void){if(overlay){DestroyWindow(overlay);overlay=0;play_cue(false);}}
typedef struct Block {struct Block *next;D len;char data[BLOCK];} Block;
enum { LOCAL_PATH=260 };
typedef struct {W folder[LOCAL_PATH],cli[LOCAL_PATH];} WhisperPaths;
typedef struct Phrase {struct Phrase *next;size_t len;char data[];} Phrase;
typedef struct {
    WhisperPaths paths;VoiceGate gate;W language[8];
    Phrase *head,*tail;unsigned queued;bool canceled;
} Local;
typedef struct {
    LOCK lock;Block*head,*tail;unsigned queued;bool stop,overrun,idle_stop;
    uint64_t last_speech;
    Buf pending,all,unpasted;W *auth;H socket;
    volatile int reader_end;char error[160];char recv_error[120];
    FOCUS target;MICROPHONE wave;WAVEHDR hdr[NBUF];char samples[NBUF][BLOCK];int prepared,next;
    bool success,clipboard_ok;Local *local;
} Session;
static Session*active;
#ifdef _WIN32
static bool local_canceled(Session*s){
    EnterCriticalSection(&s->lock);bool canceled=s->local->canceled;LeaveCriticalSection(&s->lock);
    return canceled;
}
#include "win_whisper.h"
#else  // Host protocol tests supply the subprocess boundary.
static bool whisper_paths(WhisperPaths*);
static bool whisper_decode(Session*,const Phrase*,Buf*);
#endif
static int atomic_read(volatile int*v){return __atomic_load_n(v,__ATOMIC_ACQUIRE);}
static void atomic_set(volatile int*v,int n){__atomic_store_n(v,n,__ATOMIC_RELEASE);}
static void seterr(Session*s,const char*msg){_snprintf(s->error,sizeof s->error-1,"%s",msg);}
static bool inactive(Session*s){
    EnterCriticalSection(&s->lock);
    bool expired=GetTickCount64()-s->last_speech>=IDLE_MS;
    LeaveCriticalSection(&s->lock);
    return expired;
}
// The caller holds the session lock while segmenting and enqueuing audio.
static void queue_phrase(Session*s,Clip clip){
    if(!clip.len)return;
    Local *l=s->local;
    Phrase *p=l->queued<LOCAL_QUEUE?malloc(sizeof *p+clip.len):NULL;
    if(!p){s->overrun=true;return;}
    p->next=NULL;p->len=clip.len;memcpy(p->data,clip.data,clip.len);
    if(l->tail)l->tail->next=p;else l->head=p;
    l->tail=p;l->queued++;
}
static void add_audio(Session*s,char*data,D n){
    n &= ~(D)1;
    if(!n)return;
    if(s->local){
        EnterCriticalSection(&s->lock);
        if(!s->local->canceled&&!s->overrun){
            bool activity;
            queue_phrase(s,gate_feed(&s->local->gate,data,n,&activity));
            if(activity)s->last_speech=GetTickCount64();
        }
        LeaveCriticalSection(&s->lock);return;
    }
    Block*b=malloc(sizeof *b);EnterCriticalSection(&s->lock);
    if(!b||s->queued>=300){s->overrun=true;free(b);}
    else{b->next=0;b->len=n;memcpy(b->data,data,n);
        if(s->tail)s->tail->next=b;else s->head=b;s->tail=b;s->queued++;}
    LeaveCriticalSection(&s->lock);
}
static void harvest(Session*s,bool requeue){
    for(int i=0;i<s->prepared;i++){WAVEHDR*h=&s->hdr[s->next];if(!(h->dwFlags&1))break;
        add_audio(s,h->lpData,h->dwBytesRecorded);h->dwBytesRecorded=0;
        if(requeue && waveInAddBuffer(s->wave,h,sizeof *h)){EnterCriticalSection(&s->lock);s->overrun=true;LeaveCriticalSection(&s->lock);}
        s->next=(s->next+1)%s->prepared;}
}
static void stopmic(Session*s,bool keep){
    if(!s->wave)return;waveInReset(s->wave);if(keep)harvest(s,false);
    for(int i=0;i<s->prepared;i++)waveInUnprepareHeader(s->wave,&s->hdr[i],sizeof(WAVEHDR));
    waveInClose(s->wave);s->wave=0;
    EnterCriticalSection(&s->lock);
    if(keep&&s->local&&!s->local->canceled&&!s->overrun)queue_phrase(s,gate_flush(&s->local->gate));
    s->stop=true;LeaveCriticalSection(&s->lock);
}
static bool startmic(Session*s){
    WAVEFMT fmt={1,1,RATE,RATE*2,2,16,0};if(waveInOpen(&s->wave,0xffffffff,&fmt,0,0,0))return false;
    for(int i=0;i<NBUF;i++){WAVEHDR*h=&s->hdr[i];h->lpData=s->samples[i];h->dwBufferLength=BLOCK;
        if(waveInPrepareHeader(s->wave,h,sizeof *h))return false;s->prepared++;
        if(waveInAddBuffer(s->wave,h,sizeof *h))return false;}
    play_cue(true);  // The microphone is open but not capturing yet.
    if(waveInStart(s->wave)){play_cue(false);return false;}
    return true;
}
static Buf take_segments(Session*s){
    EnterCriticalSection(&s->lock);
    Buf text=s->pending;s->pending=(Buf){0};
    LeaveCriticalSection(&s->lock);
    return text;
}
static D receive_thread(H arg){
    Session*s=arg;char chunk[8192];Buf msg={0},kind={0},text={0},partial={0};
    for(;;){D n=0;FRAME_TYPE type=0;D err=WinHttpWebSocketReceive(s->socket,chunk,sizeof chunk,&n,&type);
        if(err||type==4)break;
        if(msg.n+n>4000000||!add(&msg,chunk,n))break;
        if(type!=2)continue; // UTF8_MESSAGE vs UTF8_FRAGMENT
        if(!field(msg.data,"message_type",&kind))break;
        const char*k=kind.data?kind.data:"";
        bool committed=!strcmp(k,"committed_transcript");
        if(committed||!strcmp(k,"partial_transcript")){
            if(!field(msg.data,"text",&text))break;
            while(text.n&&(unsigned char)text.data[text.n-1]<=32)text.data[--text.n]=0;
            const char*words=text.n?ws(text.data):"";
            // Ignore keepalives that are empty or repeat the last partial.
            if(*words&&(committed||!partial.n||strcmp(words,partial.data))){
                clear(&partial);
                if(!committed&&!cat(&partial,words))break;
                EnterCriticalSection(&s->lock);
                s->last_speech=GetTickCount64();
                bool ok=!committed||append_segment(&s->pending,words);
                LeaveCriticalSection(&s->lock);
                if(!ok)break;
            }
        }else if(strcmp(k,"session_started")&&strcmp(k,"warning")){
            _snprintf(s->recv_error,sizeof s->recv_error-1,"ElevenLabs: %.85s",k);break;}
        clear(&msg);
    }
    drop(&msg);drop(&kind);drop(&text);drop(&partial);atomic_set(&s->reader_end,1);return 0;
}
static D httpstatus(H req){D code=0,n=4;WinHttpQueryHeaders(req,19|0x20000000,0,&code,&n,0);return code;}
static bool send_audio(Session*s,const void*data,D n){
    D encsize=0;CryptBinaryToStringA(data,n,0x40000001,0,&encsize);
    char*enc=malloc(encsize+1);bool ok=enc&&CryptBinaryToStringA(data,n,0x40000001,enc,&encsize);
    Buf b={0};ok=ok&&cat(&b,"{\"message_type\":\"input_audio_chunk\",\"sample_rate\":16000,\"audio_base_64\":\"")&&cat(&b,enc)&&cat(&b,"\"}");
    if(ok)ok=!WinHttpWebSocketSend(s->socket,2,b.data,(D)b.n);
    drop(&b);free(enc);return ok;
}
static bool push_live(Session*s){
    bool streamed=false;
    for(;;){
        EnterCriticalSection(&s->lock);
        if(s->idle_stop){LeaveCriticalSection(&s->lock);return true;}  // No audio after idle cutoff.
        Block*b=s->head;bool over=s->overrun;
        if(b){s->head=b->next;if(!s->head)s->tail=0;s->queued--;}
        bool had_block=b!=NULL;bool last=s->stop&&!s->head;LeaveCriticalSection(&s->lock);
        if(over){free(b);seterr(s,"Microphone or network buffer overrun.");return false;}
        if(atomic_read(&s->reader_end)){free(b);return false;}
        if(b){bool ok=send_audio(s,b->data,b->len);free(b);if(!ok)return false;streamed=true;}
        if(last)break;
        if(!had_block)Sleep(8);
    }
    if(streamed){
        const char silence[BLOCK]={0};
        for(int i=0;i<TAIL_BLOCKS;i++){
            if(atomic_read(&s->reader_end)||!send_audio(s,silence,BLOCK))return false;
        }
        for(int ms=0;ms<TAIL_WAIT_MS&&!atomic_read(&s->reader_end);ms+=10)Sleep(10);
    }
    return true;
}
static bool run_live(Session*s,H con){
    H req=WinHttpOpenRequest(con,L"GET",L"/v1/speech-to-text/realtime?model_id=scribe_v3_live&audio_format=pcm_16000"
        L"&commit_strategy=vad&vad_silence_threshold_secs=1.5&keepalive_interval_ms=4000&no_verbatim=true",0,0,0,0x800000);
    if(!req)return false;D redirects=0;WinHttpSetOption(req,88,&redirects,sizeof redirects);
    bool ok=WinHttpSetOption(req,114,0,0)&&WinHttpSendRequest(req,s->auth,0xffffffff,0,0,0,0)&&WinHttpReceiveResponse(req,0);
    D code=ok?httpstatus(req):0;
    if(code==101)s->socket=WinHttpWebSocketCompleteUpgrade(req,0);
    if(code&&code!=101)_snprintf(s->error,sizeof s->error,"Live connection rejected (HTTP %lu). Check the API key and account access.",(unsigned long)code);
    WinHttpCloseHandle(req);if(!s->socket)return false;
    H reader=CreateThread(0,0,receive_thread,s,0,0);
    ok=reader&&push_live(s);
    WinHttpWebSocketShutdown(s->socket,1000,0,0);
    if(reader&&WaitForSingleObject(reader,1200)!=0){WinHttpCloseHandle(s->socket);s->socket=0;WaitForSingleObject(reader,0xffffffff);}
    if(reader)CloseHandle(reader);if(s->socket)WinHttpCloseHandle(s->socket);
    if(*s->recv_error){seterr(s,s->recv_error);return false;}
    return ok;
}
static bool run_local(Session*s){
    Local *local=s->local;
    for(;;){
        EnterCriticalSection(&s->lock);
        bool stop=s->stop,over=s->overrun,canceled=local->canceled;
        Phrase *p=local->head;
        if(p){local->head=p->next;if(!local->head)local->tail=NULL;local->queued--;}
        LeaveCriticalSection(&s->lock);
        if(canceled||over){free(p);if(over)seterr(s,"Local dictation buffer overrun.");return !over;}
        if(!p){if(stop)return true;Sleep(8);continue;}
        Buf text={0};bool ok=whisper_decode(s,p,&text);free(p);
        // Join multiline CLI output without adding newlines to the target field.
        size_t out=0;bool space=false;
        for(size_t i=0;i<text.n;i++){
            unsigned char c=(unsigned char)text.data[i];
            if(c<=32){space=out!=0;continue;}
            if(space)text.data[out++]=' ';
            text.data[out++]=(char)c;space=false;
        }
        if(text.data)text.data[out]=0;
        EnterCriticalSection(&s->lock);
        if(ok&&out&&!local->canceled)ok=append_segment(&s->pending,text.data);
        canceled=local->canceled;
        LeaveCriticalSection(&s->lock);
        drop(&text);
        if(canceled)return true;
        if(!ok){seterr(s,"Local Whisper failed. Check the executable and Small Q8 model.");return false;}
    }
}
static D transcribe(H arg){
    Session*s=arg;
    if(s->local){s->success=run_local(s);PostMessageW(mainwin,EV_DONE,(UP)s,0);return 0;}
    H http=WinHttpOpen(L"JustTalk/1.0",4,0,0,0),con=0;
    if(http){WinHttpSetTimeouts(http,8000,8000,12000,30000);con=WinHttpConnect(http,L"api.elevenlabs.io",443,0);}
    s->success=con&&run_live(s,con);
    if(!s->success&&!*s->error)seterr(s,"The live connection stopped. Check your connection and ElevenLabs key.");
    if(con)WinHttpCloseHandle(con);if(http)WinHttpCloseHandle(http);
    PostMessageW(mainwin,EV_DONE,(UP)s,0);return 0;
}
static bool copytext(S s){
    size_t n=(wcslen(s)+1)*2;H h=GlobalAlloc(2,n);if(!h)return false;
    void*p=GlobalLock(h);if(!p){GlobalFree(h);return false;}memcpy(p,s,n);GlobalUnlock(h);
    for(int i=0;i<20;i++){if(OpenClipboard(mainwin)){
        B ok=EmptyClipboard()&&SetClipboardData(13,h)!=NULL;CloseClipboard();if(!ok)GlobalFree(h);return ok;}
        Sleep(10);}GlobalFree(h);return false;
}
static bool same_focus(FOCUS target){
    FOCUS now=focus();return target.hwndActive&&target.hwndFocus&&target.hwndActive==now.hwndActive&&target.hwndFocus==now.hwndFocus;
}
static bool paste(FOCUS target){
    if(!same_focus(target))return false;
    unsigned mods[]={16,17,18,91,92};for(int i=0;i<5;i++)if(GetAsyncKeyState(mods[i])&0x8000)return false;
    INPUT keys[4]={0};unsigned vk[]={17,86,86,17};
    for(int i=0;i<4;i++){keys[i].type=1;keys[i].ki.wVk=vk[i];keys[i].ki.dwFlags=i>=2?2:0;}
    if(SendInput(4,keys,sizeof(INPUT))==4)return true;SendInput(2,keys+2,sizeof(INPUT));return false;
}
static void release_session(Session*s){
    stopmic(s,false);while(s->head){Block*n=s->head->next;free(s->head);s->head=n;}
    if(s->local){
        while(s->local->head){Phrase*p=s->local->head;s->local->head=p->next;free(p);}
        free(s->local);
    }
    drop(&s->pending);drop(&s->all);drop(&s->unpasted);wipe_key(s->auth);DeleteCriticalSection(&s->lock);free(s);
}
static void begin(void){
    if(active)return;
    if(!use_local&&(!apiKey||!*apiKey)){ShowWindow(mainwin,9);SetForegroundWindow(mainwin);SetFocus(keybox);alert(L"Save your ElevenLabs API key first.");return;}
    WhisperPaths paths;
    if(use_local&&!whisper_paths(&paths)){
        ShowWindow(mainwin,9);SetForegroundWindow(mainwin);
        alert(L"Place whisper-cli.exe, its DLLs, and ggml-small-q8_0.bin in the whisper folder beside JustTalk.exe.");return;
    }
    if(!RegisterHotKey(mainwin,ESC_ID,0x4000,27)){alert(L"Escape is already reserved by another app.");return;}
    Session*s=calloc(1,sizeof *s);
    if(!s){UnregisterHotKey(mainwin,ESC_ID);alert(L"Could not allocate dictation memory.");return;}
    InitializeCriticalSection(&s->lock);s->target=focus();s->last_speech=GetTickCount64();
    if(use_local){
        s->local=calloc(1,sizeof *s->local);
        if(s->local){s->local->paths=paths;s->local->gate.noise=60;wcscpy(s->local->language,language);}
    }else{
        s->auth=calloc(wcslen(apiKey)+24,sizeof(W));
        if(s->auth){wcscpy(s->auth,L"xi-api-key: ");wcscat(s->auth,apiKey);wcscat(s->auth,L"\r\n");}
    }
    bool recording=(s->local||s->auth)&&startmic(s);
    if(recording)show_overlay();
    H worker=recording&&overlay?CreateThread(0,0,transcribe,s,0,0):NULL;
    if(!worker){UnregisterHotKey(mainwin,ESC_ID);release_session(s);
        if(overlay)hide_overlay();else if(recording)play_cue(false);
        alert(L"Could not start recording. Check the default microphone and Windows microphone permissions.");return;}
    CloseHandle(worker);active=s;settings_enabled(false);
    status(use_local?L"Listening locally. Pause to paste; Escape stops.":L"Listening. Pause to paste; Escape stops.");
}
static void end(bool idle){
    if(!active||!active->wave)return;
    EnterCriticalSection(&active->lock);active->idle_stop=idle;LeaveCriticalSection(&active->lock);
    stopmic(active,!idle||active->local);UnregisterHotKey(mainwin,ESC_ID);hide_overlay();
    status(idle?L"Stopped after 5 seconds of inactivity.":L"Finishing transcription…");
}
static W *recover=NULL;
static void deliver_segments(Session*s){
    Buf text=take_segments(s);
    if(text.n){
        size_t before=s->all.n;
        if(append_segment(&s->all,text.data)){
            W *chunk=wide(s->all.data+before);
            bool pasted=chunk&&same_focus(s->target)&&copytext(chunk)&&paste(s->target);
            free(chunk);
            if(!pasted){
                // After a lost segment, keep everything not yet pasted together.
                s->target=(FOCUS){0};
                W *pending=append_segment(&s->unpasted,text.data)?wide(s->unpasted.data):NULL;
                s->clipboard_ok=pending&&copytext(pending);free(pending);
                if(s->wave)status(s->clipboard_ok?L"Listening. Text copied, not pasted.":
                    L"Listening. Clipboard busy; use Copy last transcript to retry.");
            }
        }
    }
    drop(&text);
}
static void complete(Session*s){
    UnregisterHotKey(mainwin,ESC_ID);stopmic(s,false);hide_overlay();deliver_segments(s);
    active=0;settings_enabled(true);
    if(s->idle_stop){
        if(s->unpasted.n)status(s->clipboard_ok?L"Stopped after inactivity. Unpasted text is on the clipboard.":
            L"Stopped after inactivity. Clipboard busy; use Copy last transcript to retry.");
        else status(L"Stopped after 5 seconds of inactivity.");
    }
    else if(!s->success){W*error=wide(s->error);status(error?error:L"Transcription failed.");free(error);ShowWindow(mainwin,4);}
    else if(!s->all.n)status(L"Stopped. No speech recognized.");
    else if(!s->unpasted.n)status(L"Stopped. Transcript pasted.");
    else if(s->clipboard_ok)status(L"Stopped. Unpasted text is on the clipboard.");
    else status(L"Stopped. Clipboard busy; use Copy last transcript to retry.");
    if(s->all.n){W *latest=wide(s->all.data);if(latest){free(recover);recover=latest;}}
    release_session(s);
}
static IP procedure(GUIWINDOW window,GUIMESSAGE message,UP w,IP l){
    switch(message){
    case 0x111:
        if((w&0xffff)==2&&(w>>16)==1&&!active)settings_enabled(true);
        if((w&0xffff)==6&&(w>>16)==1&&!active)settings_enabled(true);
        if((w&0xffff)==4&&!active)savesettings();
        if((w&0xffff)==5){
            W *current=active&&active->all.n?wide(active->all.data):NULL;
            S text=current?current:recover;
            status(!text?L"No transcript available to copy.":copytext(text)?L"Last transcript copied.":L"Clipboard busy.");
            free(current);
        }
        return 0;
    case 0x312:if((int)w==hotid)begin();else if(w==ESC_ID)end(false);return 0;
    case 0x113:
        if(active){
            if(active->wave){
                // Only the paid live service stops on inactivity; local dictation listens until stopped.
                if(active->local)harvest(active,true);
                else if(inactive(active))end(true);
                else harvest(active,true);
            }
            if(!quit_requested)deliver_segments(active);
        }
        return 0;
    case EV_DONE:
        if((Session*)w==active){
            if(quit_requested){release_session(active);active=NULL;DestroyWindow(window);}
            else complete(active);
        }
        return 0;
    case 0x10:
        if(quit_requested)return 0;
        if(active){
            if(MessageBoxW(window,L"Quit and discard pending dictation?",APP,0x24)!=6)return 0;
            // MessageBox can pump EV_DONE and complete the current session.
            if(active&&active->local){
                quit_requested=true;
                EnterCriticalSection(&active->lock);active->local->canceled=true;LeaveCriticalSection(&active->lock);
                end(false);return 0;
            }
            end(true);
        }
        DestroyWindow(window);return 0;
    case 2:PostQuitMessage(0);return 0;
    }return DefWindowProcW(window,message,w,l);
}
void start(void){
    H mutex=CreateMutexW(0,0,L"Local\\JustTalk.Desktop.v1");
    if(mutex&&GetLastError()==183){H existing=FindWindowW(CLASSNAME,0);if(existing){ShowWindow(existing,9);SetForegroundWindow(existing);}ExitProcess(0);}
    instance=GetModuleHandleW(0);SetProcessDPIAware();font=GetStockObject(17);
    CLASS c={.lpfnWndProc=procedure,.hInstance=instance,.hIcon=LoadIconW(instance,(S)1),.hCursor=LoadCursorW(0,(S)32512),.hbrBackground=(H)16,.lpszClassName=CLASSNAME};
    if(!RegisterClassW(&c))ExitProcess(1);loadsettings();
    mainwin=CreateWindowExW(0,CLASSNAME,APP,0x00ca0000,0x80000000,0x80000000,510,440,0,0,instance,0);
    if(!mainwin)ExitProcess(1);
    control(mainwin,L"STATIC",L"Transcription model",0,20,17,465,20,0);
    enginebox=control(mainwin,L"COMBOBOX",L"",0x10000|3,20,39,455,110,2);
    SendMessageW(enginebox,0x143,0,(IP)L"ElevenLabs Scribe v3 Live"); // CB_ADDSTRING
    SendMessageW(enginebox,0x143,0,(IP)L"Whisper Small Q8 (local CPU)");
    SendMessageW(enginebox,0x14e,use_local?1:0,0); // CB_SETCURSEL
    control(mainwin,L"STATIC",L"Spoken language (local model)",0,20,75,465,20,0);
    languagebox=control(mainwin,L"COMBOBOX",L"",0x10000|3,20,97,455,90,6);
    SendMessageW(languagebox,0x143,0,(IP)L"Auto detect");
    SendMessageW(languagebox,0x143,0,(IP)L"Português");
    SendMessageW(languagebox,0x143,0,(IP)L"English");
    SendMessageW(languagebox,0x14e,!wcscmp(language,L"pt")?1:!wcscmp(language,L"en")?2:0,0);
    control(mainwin,L"STATIC",L"ElevenLabs API key",0,20,133,465,20,0);
    keybox=control(mainwin,L"EDIT",L"",0x800000|0x10000|0x20|0x80,20,155,455,24,1);
    SendMessageW(keybox,0xc5,590,0);
    control(mainwin,L"STATIC",apiKey?L"A key is saved. Enter a new key here to replace it.":L"Saved once in Windows Credential Manager.",0,20,184,455,20,0);
    control(mainwin,L"STATIC",L"Start shortcut",0,20,217,455,20,0);
    shortcutbox=control(mainwin,L"EDIT",shortname,0x800000|0x10000|0x80,20,240,455,24,3);
    SendMessageW(shortcutbox,0xc5,85,0);
    control(mainwin,L"STATIC",L"Pause to paste. Escape stops listening.",0,20,268,455,22,0);
    savebtn=control(mainwin,L"BUTTON",L"Save settings",0x10000|1,20,301,118,32,4);
    control(mainwin,L"BUTTON",L"Copy last transcript",0x10000,151,301,150,32,5);
    statusbox=control(mainwin,L"STATIC",readytext,0,20,353,465,37,0);
    settings_enabled(true);
    registered=RegisterHotKey(mainwin,hotid,0x4000|shortcut.mods,shortcut.key);
    if(!registered)status(L"Shortcut unavailable. Enter another and save.");
    else if(!apiKey&&!use_local)status(L"Enter your API key above to start.");
    SetTimer(mainwin,1,25,0);ShowWindow(mainwin,1);SetFocus(use_local?enginebox:apiKey?shortcutbox:keybox);
    MSG m;while(GetMessageW(&m,0,0,0)>0){
        if(m.message==0x312||!IsDialogMessageW(mainwin,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
    wipe_key(apiKey);free(recover);ExitProcess(0);
}
