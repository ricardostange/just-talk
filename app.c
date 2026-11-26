#include "win.h"
#include "core.h"
#define EV_PREVIEW 0x8011
#define EV_DONE 0x8012
#define EV_LIVE_LOST 0x8013
#define ESC_ID 200
#define RATE 16000
#define BLOCK 3200
#define NBUF 12
#define TITLE APP
#define CREDNAME L"ElevenLabs Live Dictation"
static H mainwin,modebox,keybox,shortcutbox,savebtn,statusbox,instance,font,overlay,preview,heading;
static Shortcut shortcut={0x77,3};static int hotid=101;static bool registered,dual;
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
static void settings_enabled(bool yes){EnableWindow(keybox,yes);EnableWindow(modebox,yes);EnableWindow(shortcutbox,yes);EnableWindow(savebtn,yes);}
static void loadsettings(void){
    W pref[92]={0}; D n=sizeof pref; Shortcut candidate;
    if (!RegGetValueW(HKCU,CFG,L"Preferences",8,0,pref,&n) && n>=6 && n<=sizeof pref-2 &&
        !(n%2) && pref[n/2-1]==0 && pref[0]<=1 && parse_shortcut(pref+1,&candidate)) {
        dual=(pref[0]==1);shortcut=candidate;wcscpy(shortname,pref+1);
    }
    CRED *c=NULL;if(CredReadW(CREDNAME,1,0,&c)){
        if(c->CredentialBlobSize&&c->CredentialBlobSize<600){char *s=calloc(c->CredentialBlobSize+1,1);if(s){memcpy(s,c->CredentialBlob,c->CredentialBlobSize);apiKey=wide(s);
            volatile char*p=s;for(D i=0;i<c->CredentialBlobSize;i++)p[i]=0;free(s);}}CredFree(c);}
}
static void savesettings(void){
    W key[600]={0},name[90];GetWindowTextW(shortcutbox,name,90);Shortcut next;
    if(!parse_shortcut(name,&next)){alert(L"Use Ctrl, Alt, Shift, or Win plus a letter, digit, Space, or F-key. For example, Ctrl+Shift+Space. Windows reserves F12.");return;}
    GetWindowTextW(keybox,key,600);
    for (W *k=key; *k; ++k) {
        if (*k<=32 || *k>=127) {alert(L"Paste the API key without spaces or line breaks.");return;}
    }
    if(!*key&&(!apiKey||!*apiKey)){alert(L"Enter your ElevenLabs API key.");return;}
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
    unsigned selected=SendMessageW(modebox,0x147,0,0)==1;
    REGHANDLE reg=0;bool ok=!RegCreateKeyExW(HKCU,CFG,0,0,0,2,0,&reg,0);
    if(ok){
        W pref[92]={0}; pref[0]=(W)selected;wcscpy(pref+1,name);
        ok=!RegSetValueExW(reg,L"Preferences",0,3,(const unsigned char*)pref,(wcslen(name)+2)*sizeof(W));
        RegCloseKey(reg);
    }
    if(!ok){if(change)UnregisterHotKey(mainwin,newid);alert(L"Windows could not save your preferences.");return;}
    if(change){if(registered)UnregisterHotKey(mainwin,hotid);hotid=newid;registered=true;}
    dual=selected;shortcut=next;wcscpy(shortname,name);status(L"Settings saved. You can minimize this window.");
}
static void show_overlay(void){
    MONITOR m={.cbSize=sizeof m};m.rcWork=(RECT){0,0,1000,700};
    GetMonitorInfoW(MonitorFromWindow(GetForegroundWindow(),2),&m);
    int width=m.rcWork.right-m.rcWork.left-32;if(width>620)width=620;
    int x=(m.rcWork.left+m.rcWork.right-width)/2,y=m.rcWork.bottom-130;
    overlay=CreateWindowExW(0x08000000|0x80|0x8|0x80000|0x20,L"STATIC",L"",0x80800000,x,y,width,108,0,0,instance,0);
    heading=control(overlay,L"STATIC",L"Listening   ·   Escape to insert",0,12,8,width-24,20,1);
    preview=control(overlay,L"EDIT",L"",0x4|0x40|0x800,12,32,width-24,62,2);
    SetLayeredWindowAttributes(overlay,0,248,2);ShowWindow(overlay,4);
}
typedef struct Block {struct Block *next;D len;char data[BLOCK];} Block;
typedef struct {
    LOCK lock;Block*head,*tail;unsigned queued;bool stop,overrun,twopass;
    Buf recording,stable,draft;W *auth;H socket;
    volatile int received,reader_end;int requested;char error[160];char recv_error[120];
    FOCUS target;MICROPHONE wave;WAVEHDR hdr[NBUF];char samples[NBUF][BLOCK];int prepared,next;
    W *result;bool success,fallback;
} Session;
static Session*active;
static int atomic_read(volatile int*v){return __atomic_load_n(v,__ATOMIC_ACQUIRE);}
static void atomic_set(volatile int*v,int n){__atomic_store_n(v,n,__ATOMIC_RELEASE);}
static void seterr(Session*s,const char*msg){_snprintf(s->error,sizeof s->error-1,"%s",msg);}
static void add_audio(Session*s,char*data,D n){
    if(!n)return;Block*b=malloc(sizeof *b);EnterCriticalSection(&s->lock);
    if(!b||s->queued>300||(s->twopass&&!add(&s->recording,data,n))){s->overrun=true;free(b);}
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
    EnterCriticalSection(&s->lock);s->stop=true;LeaveCriticalSection(&s->lock);
}
static bool startmic(Session*s){
    WAVEFMT fmt={1,1,RATE,RATE*2,2,16,0};if(waveInOpen(&s->wave,0xffffffff,&fmt,0,0,0))return false;
    for(int i=0;i<NBUF;i++){WAVEHDR*h=&s->hdr[i];h->lpData=s->samples[i];h->dwBufferLength=BLOCK;
        if(waveInPrepareHeader(s->wave,h,sizeof *h))return false;s->prepared++;
        if(waveInAddBuffer(s->wave,h,sizeof *h))return false;}
    return !waveInStart(s->wave);
}
static Buf live_text(Session*s){Buf t={0};if(s->stable.n)add(&t,s->stable.data,s->stable.n);
    if(s->draft.n)append_segment(&t,s->draft.data);return t;}
static void publish_preview(Session*s){
    Buf all=live_text(s);const char*p=all.data?all.data:"";
    if(all.n>1400){p+=all.n-1400;while(((unsigned char)*p&0xc0)==0x80)p++;}
    W*w=wide(p);if(w&&!PostMessageW(mainwin,EV_PREVIEW,(UP)s,(IP)w))free(w);drop(&all);
}
static D receive_thread(H arg){
    Session*s=arg;char chunk[8192];Buf msg={0},kind={0},text={0};
    for(;;){D n=0;FRAME_TYPE type=0;D err=WinHttpWebSocketReceive(s->socket,chunk,sizeof chunk,&n,&type);
        if(err||type==4)break;
        if(msg.n>4000000||!add(&msg,chunk,n))break;
        if(type!=2)continue; // UTF8_MESSAGE vs UTF8_FRAGMENT
        if(!field(msg.data,"message_type",&kind))break;
        const char*k=kind.data?kind.data:"";
        if(!strcmp(k,"partial_transcript")||!strcmp(k,"committed_transcript")){
            if(!field(msg.data,"text",&text))break;
            clear(&s->draft);
            if(!strcmp(k,"committed_transcript")){if(!append_segment(&s->stable,text.data?text.data:""))break;
                __atomic_add_fetch(&s->received,1,__ATOMIC_RELEASE);}
            else if(!add(&s->draft,text.data,text.n))break;
            publish_preview(s);
        }else if(strcmp(k,"session_started")&&strcmp(k,"warning")){
            _snprintf(s->recv_error,sizeof s->recv_error-1,"ElevenLabs: %.85s",k);break;}
        clear(&msg);
    }
    drop(&msg);drop(&kind);drop(&text);atomic_set(&s->reader_end,1);return 0;
}
static D httpstatus(H req){D code=0,n=4;WinHttpQueryHeaders(req,19|0x20000000,0,&code,&n,0);return code;}
static bool send_audio(Session*s,const void*data,D n,bool commit){
    D encsize=0;CryptBinaryToStringA(data,n,0x40000001,0,&encsize);
    char*enc=malloc(encsize+1);bool ok=enc&&CryptBinaryToStringA(data,n,0x40000001,enc,&encsize);
    Buf b={0};ok=ok&&cat(&b,"{\"message_type\":\"input_audio_chunk\",\"sample_rate\":16000,\"audio_base_64\":\"")&&cat(&b,enc)&&cat(&b,commit?"\",\"commit\":true}":"\"}");
    if(ok)ok=!WinHttpWebSocketSend(s->socket,2,b.data,(D)b.n);
    if(ok&&commit)s->requested++;drop(&b);free(enc);return ok;
}
static bool push_live(Session*s){
    D segment=0;
    for(;;){
        EnterCriticalSection(&s->lock);Block*b=s->head;bool over=s->overrun;
        if(b){s->head=b->next;if(!s->head)s->tail=0;s->queued--;}
        bool had_block=b!=NULL;bool last=s->stop&&!s->head;LeaveCriticalSection(&s->lock);
        if(over){free(b);seterr(s,"Microphone or network buffer overrun.");return false;}
        if(atomic_read(&s->reader_end)){free(b);return false;}
        if(b){segment+=b->len;bool commit=segment>=24*RATE*2;
            bool ok=send_audio(s,b->data,b->len,commit);free(b);if(!ok)return false;if(commit)segment=0;}
        if(last){if(segment){
                D n=segment<4*RATE?4*RATE-segment:3200;
                char*silence=calloc(n,1);bool ok=silence&&send_audio(s,silence,n,true);free(silence);if(!ok)return false;}
            for(int i=0;i<1250;i++){if(atomic_read(&s->received)>=s->requested)return true;
                if(atomic_read(&s->reader_end))break;Sleep(8);}seterr(s,"Final live response timed out.");return false;}
        if(!had_block)Sleep(8);
    }
}
static bool run_live(Session*s,H con){
    H req=WinHttpOpenRequest(con,L"GET",L"/v1/speech-to-text/realtime?model_id=scribe_v3_live&audio_format=pcm_16000&commit_strategy=manual",0,0,0,0x800000);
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
    if(*s->recv_error)seterr(s,s->recv_error);return ok;
}
static void u32(char*p,D n){for(int i=0;i<4;i++)p[i]=(char)(n>>(8*i));}
static bool wavform(const Buf*pcm,Buf*b){
    const char*pre="--JustTalkBoundary4E74\r\nContent-Disposition: form-data; name=\"";
    const char*middle="\"\r\n\r\n";
    char wav[44]="RIFF";memcpy(wav+8,"WAVEfmt ",8);u32(wav+4,(D)pcm->n+36);u32(wav+16,16);
    wav[20]=1;wav[22]=1;u32(wav+24,RATE);u32(wav+28,RATE*2);wav[32]=2;wav[34]=16;
    memcpy(wav+36,"data",4);u32(wav+40,(D)pcm->n);
    return cat(b,pre)&&cat(b,"model_id")&&cat(b,middle)&&cat(b,"scribe_v3\r\n")&&
        cat(b,pre)&&cat(b,"tag_audio_events")&&cat(b,middle)&&cat(b,"false\r\n")&&
        cat(b,pre)&&cat(b,"timestamps_granularity")&&cat(b,middle)&&cat(b,"none\r\n")&&
        cat(b,pre)&&cat(b,"file\"; filename=\"dictation.wav\"\r\nContent-Type: audio/wav\r\n\r\n")&&
        add(b,wav,sizeof wav)&&add(b,pcm->data,pcm->n)&&cat(b,"\r\n--JustTalkBoundary4E74--\r\n");
}
static W *batch(Session*s,H con){
    if(s->recording.n<3200)return NULL;Buf body={0},response={0},text={0};
    H req=WinHttpOpenRequest(con,L"POST",L"/v1/speech-to-text",0,0,0,0x800000);
    W*result=0;if(req){D redirects=0;WinHttpSetOption(req,88,&redirects,4);
        W headers[900];wcscpy(headers,s->auth);wcscat(headers,L"Content-Type: multipart/form-data; boundary=JustTalkBoundary4E74\r\n");
        if(wavform(&s->recording,&body)&&WinHttpSendRequest(req,headers,0xffffffff,body.data,(D)body.n,(D)body.n,0)
            &&WinHttpReceiveResponse(req,0)&&httpstatus(req)==200){
            char block[8192];D n;while(WinHttpReadData(req,block,sizeof block,&n)){
                if(!n){if(response.data&&field(response.data,"text",&text)&&text.n)result=wide(text.data);break;}
                if(response.n>8000000||!add(&response,block,n))break;}}
        WinHttpCloseHandle(req);}
    drop(&body);drop(&text);drop(&response);return result;
}
static D transcribe(H arg){
    Session*s=arg;H http=WinHttpOpen(L"JustTalk/1.0",4,0,0,0),con=0;bool live=false;
    if(http){WinHttpSetTimeouts(http,8000,8000,12000,60000);con=WinHttpConnect(http,L"api.elevenlabs.io",443,0);}
    if(con)live=run_live(s,con);
    if(!live && s->twopass) {
        // Audio is retained separately from the network queue in second-pass mode.
        PostMessageW(mainwin,EV_LIVE_LOST,(UP)s,0);
        for(;;) {
            EnterCriticalSection(&s->lock);
            Block *pending=s->head;
            s->head=s->tail=NULL; s->queued=0;
            bool done=s->stop||s->overrun;
            LeaveCriticalSection(&s->lock);
            while(pending){Block*next=pending->next;free(pending);pending=next;}
            if(done)break;
            Sleep(20);
        }
    }
    EnterCriticalSection(&s->lock);bool finished=s->stop;bool over=s->overrun;LeaveCriticalSection(&s->lock);
    if(finished&&!over&&s->twopass&&con){s->result=batch(s,con);s->fallback=!s->result;}
    if(!s->result){Buf combined=live_text(s);s->result=wide(combined.data);drop(&combined);}
    s->success=finished&&!over&&(live||(s->twopass&&!s->fallback));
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
static bool paste(FOCUS target){
    FOCUS now=focus();if(!target.hwndActive||target.hwndActive!=now.hwndActive||target.hwndFocus!=now.hwndFocus)return false;
    unsigned mods[]={16,17,18,91,92};for(int i=0;i<5;i++)if(GetAsyncKeyState(mods[i])&0x8000)return false;
    INPUT keys[4]={0};unsigned vk[]={17,86,86,17};
    for(int i=0;i<4;i++){keys[i].type=1;keys[i].ki.wVk=vk[i];keys[i].ki.dwFlags=i>=2?2:0;}
    if(SendInput(4,keys,sizeof(INPUT))==4)return true;SendInput(2,keys+2,sizeof(INPUT));return false;
}
static void release_session(Session*s){
    stopmic(s,false);while(s->head){Block*n=s->head->next;free(s->head);s->head=n;}
    drop(&s->recording);drop(&s->stable);drop(&s->draft);wipe_key(s->auth);free(s->result);DeleteCriticalSection(&s->lock);free(s);
}
static void begin(void){
    if(active)return;if(!apiKey||!*apiKey){ShowWindow(mainwin,9);SetForegroundWindow(mainwin);SetFocus(keybox);alert(L"Save your ElevenLabs API key first.");return;}
    if(!RegisterHotKey(mainwin,ESC_ID,0x4000,27)){alert(L"Escape is already reserved by another app.");return;}
    Session*s=calloc(1,sizeof *s);if(!s){UnregisterHotKey(mainwin,ESC_ID);return;}
    InitializeCriticalSection(&s->lock);s->twopass=dual;
    s->auth=calloc(wcslen(apiKey)+24,sizeof(W));
    bool ok=s->auth&&startmic(s);
    if(ok){wcscpy(s->auth,L"xi-api-key: ");wcscat(s->auth,apiKey);wcscat(s->auth,L"\r\n");
        show_overlay();ok=overlay&&heading&&preview;}
    H worker=ok?CreateThread(0,0,transcribe,s,0,0):NULL;
    if(!worker){UnregisterHotKey(mainwin,ESC_ID);release_session(s);if(overlay)DestroyWindow(overlay);overlay=0;
        alert(L"Could not start recording. Check the default microphone and Windows microphone permissions.");return;}
    CloseHandle(worker);active=s;settings_enabled(false);status(L"Listening. Press Escape to insert.");
}
static void end(void){
    if(!active||!active->wave)return;active->target=focus();stopmic(active,true);
    SetWindowTextW(heading,active->twopass?L"Finishing with Scribe v3…":L"Finishing transcription…");
}
static W *recover=NULL;
static void complete(Session*s){
    UnregisterHotKey(mainwin,ESC_ID);stopmic(s,false);bool copied=false,didpaste=false;
    if(s->result&&*s->result){copied=copytext(s->result);if(copied&&s->success)didpaste=paste(s->target);}
    if(copied&&!didpaste)SetWindowTextW(heading,L"Transcript copied. Use Ctrl+V to paste.");
    DestroyWindow(overlay);overlay=0;active=0;settings_enabled(true);
    if(!s->success){W*error=wide(s->error);status(error?error:L"Transcription failed.");free(error);ShowWindow(mainwin,4);}
    else if(!s->result||!*s->result)status(L"No speech was recognized.");
    else if(!copied)status(L"Clipboard busy. Use Copy last transcript to recover your text.");
    else if(!didpaste)status(L"Transcript copied. Press Ctrl+V in the intended field.");
    else if(s->fallback)status(L"Inserted live transcript. The second pass was unavailable.");
    else status(readytext);
    if(s->result&&*s->result){free(recover);recover=s->result;s->result=0;}
    release_session(s);
}
static IP procedure(GUIWINDOW window,GUIMESSAGE message,UP w,IP l){
    switch(message){
    case 0x111:
        if((w&0xffff)==4&&!active)savesettings();
        if((w&0xffff)==5){if(recover&&copytext(recover))status(L"Last transcript copied.");else status(L"No transcript available to copy.");}
        return 0;
    case 0x312:if((int)w==hotid)begin();else if(w==ESC_ID)end();return 0;
    case 0x113:if(active&&active->wave)harvest(active,true);return 0;
    case EV_PREVIEW:{W*t=(W*)l;if((Session*)w==active&&t){SetWindowTextW(preview,t);SendMessageW(preview,0xb1,wcslen(t),-1);SendMessageW(preview,0xb7,0,0);}free(t);return 0;}
    case EV_LIVE_LOST:if((Session*)w==active && active->wave)
        SetWindowTextW(heading,L"Live preview unavailable. Escape to transcribe the recording.");return 0;
    case EV_DONE:if((Session*)w==active)complete(active);return 0;
    case 0x10:
        if(active){if(MessageBoxW(window,L"Quit and discard the current dictation?",APP,0x24)!=6)return 0;}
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
    mainwin=CreateWindowExW(0,CLASSNAME,APP,0x00ca0000,0x80000000,0x80000000,510,387,0,0,instance,0);
    if(!mainwin)ExitProcess(1);
    control(mainwin,L"STATIC",L"ElevenLabs API key",0,20,17,465,20,0);
    keybox=control(mainwin,L"EDIT",L"",0x800000|0x10000|0x20|0x80,20,39,455,24,1);
    SendMessageW(keybox,0xc5,590,0);
    control(mainwin,L"STATIC",apiKey?L"A key is saved. Enter a new key here to replace it.":L"Saved once in Windows Credential Manager.",0,20,68,455,20,0);
    control(mainwin,L"STATIC",L"Transcription mode",0,20,101,455,20,0);
    modebox=control(mainwin,L"COMBOBOX",L"",3|0x10000|0x200000,20,123,455,120,2);
    SendMessageW(modebox,0x143,0,(IP)L"Live only");SendMessageW(modebox,0x143,0,(IP)L"Live preview + second pass on Escape");
    SendMessageW(modebox,0x14e,dual,0);
    control(mainwin,L"STATIC",L"Start shortcut",0,20,167,455,20,0);
    shortcutbox=control(mainwin,L"EDIT",shortname,0x800000|0x10000|0x80,20,190,455,24,3);
    SendMessageW(shortcutbox,0xc5,85,0);
    control(mainwin,L"STATIC",L"Example: Ctrl+Shift+Space. Escape always finishes dictation.",0,20,218,455,22,0);
    savebtn=control(mainwin,L"BUTTON",L"Save settings",0x10000|1,20,251,118,32,4);
    control(mainwin,L"BUTTON",L"Copy last transcript",0x10000,151,251,148,32,5);
    statusbox=control(mainwin,L"STATIC",readytext,0,20,303,465,37,0);
    registered=RegisterHotKey(mainwin,hotid,0x4000|shortcut.mods,shortcut.key);
    if(!registered)status(L"Shortcut unavailable. Enter another and save.");
    else if(!apiKey)status(L"Enter your API key above to start.");
    SetTimer(mainwin,1,25,0);ShowWindow(mainwin,1);SetFocus(apiKey?modebox:keybox);
    MSG m;while(GetMessageW(&m,0,0,0)>0){
        if(m.message==0x312||!IsDialogMessageW(mainwin,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}
    wipe_key(apiKey);ExitProcess(0);
}
