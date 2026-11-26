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
static Session *test_session;
static int send_count,commits,read_count,batches,failbatch,faillive;
static volatile int closing,ws_sent;
static pthread_t reader;
static D(*receivefn)(H);
static void *pump(void *arg){receivefn(arg);return NULL;}
H CreateThread(H a,size_t b,D(*fn)(H),H arg,D d,D*e){receivefn=fn;assert(!pthread_create(&reader,0,pump,arg));return (H)7;}
D WaitForSingleObject(H h,D ms){pthread_join(reader,0);return 0;}
void Sleep(D d){usleep(d*100);}
B CloseHandle(H h){return true;}
void EnterCriticalSection(LOCK *l){}
void LeaveCriticalSection(LOCK *l){}
int MultiByteToWideChar(D a,D b,const char*s,int n,W *out,int size){int count=strlen(s)+1;if(out){assert(size>=count);for(int i=0;i<count;i++)out[i]=(unsigned char)s[i];}return count;}
H WinHttpOpen(S a,D b,S c,S d,D e){return (H)1;}
B WinHttpSetTimeouts(H h,int a,int b,int c,int d){return true;}
H WinHttpConnect(H h,S host,U port,D f){assert(w_equal(host,L"api.elevenlabs.io")&&port==443);return (H)2;}
H WinHttpOpenRequest(H h,S verb,S path,S a,S b,S*c,D flags){
 assert(flags==0x800000);
 if(w_equal(verb,L"GET")){assert(contains16(path,L"model_id=scribe_v3_live"));return (H)3;}
 assert(w_equal(verb,L"POST")&&w_equal(path,L"/v1/speech-to-text"));return (H)4;}
B WinHttpSetOption(H h,D opt,void*p,D n){return true;}
B WinHttpSendRequest(H h,S headers,D hn,void*body,D len,D total,UP c){
 assert(contains16(headers,L"xi-api-key: unit-test"));
 if(h==(H)4){batches++;assert(contains16(headers,L"multipart/form-data"));assert(len==total);
 char*p=memmem(body,len,"RIFF",4);assert(p&&!memcmp(p+8,"WAVEfmt ",8));
 assert(memmem(body,len,"scribe_v3\r\n",11));assert(memmem(body,len,"dictation.wav",13));
 assert(p[20]==1&&p[22]==1&&p[34]==16);
 assert(!memcmp(p+44,test_session->recording.data,test_session->recording.n));
 assert((unsigned char)p[40]+((unsigned char)p[41]<<8)==test_session->recording.n);}
 return true;}
B WinHttpReceiveResponse(H h,H r){return true;}
B WinHttpQueryHeaders(H h,D f,S s,void*out,D*n,D*i){*(D*)out=h==(H)3?(faillive?401:101):(failbatch?429:200);return true;}
H WinHttpWebSocketCompleteUpgrade(H h,UP b){return (H)5;}
B WinHttpCloseHandle(H h){return true;}
D WinHttpWebSocketShutdown(H h,U c,void*b,D n){atomic_set(&closing,1);return 0;}
B CryptBinaryToStringA(const unsigned char*data,D n,D flags,char*out,D*size){assert(n>0&&flags==0x40000001);if(out)memcpy(out,"QQ==",5);*size=5;return true;}
D WinHttpWebSocketSend(H h,int type,void *p,D len){assert(type==2&&strstr(p,"\"sample_rate\":16000"));send_count++;if(strstr(p,"\"commit\":true"))commits++;atomic_set(&ws_sent,send_count);return 0;}
D WinHttpWebSocketReceive(H h,void *buf,D len,D*n,int*type){
 const char*msg=NULL;
 if(read_count==0)msg="{\"message_type\":\"session_started\"}";
 if(read_count==1){while(!atomic_read(&ws_sent))usleep(100);msg="{\"message_type\":\"partial_transcript\",\"text\":\"Liv\"}";}
 if(read_count==2){while(atomic_read(&ws_sent)<3)usleep(100);msg="{\"message_type\":\"committed_transcript\",\"text\":\"Live words.\"}";}
 if(!msg){while(!atomic_read(&closing))usleep(100);*type=4;*n=0;return 0;}
 read_count++;*n=strlen(msg);*type=2;memcpy(buf,msg,*n);return 0;}
B WinHttpReadData(H h,void*buf,D len,D*n){
 static bool sent=false;if(sent){sent=false;*n=0;return true;}
 const char*j="{\"words\":[{\"text\":\"nested\"}],\"text\":\"Second pass.\"}";*n=strlen(j);memcpy(buf,j,*n);sent=true;return true;}
B PostMessageW(H h,D m,UP w,IP l){if(m==EV_PREVIEW)free((void*)l);return true;}
static void session_test(bool second,bool fail_batch,bool fail_live,S expected){
 Session s={0};test_session=&s;s.twopass=second;s.auth=L"xi-api-key: unit-test\r\n";
 char a[BLOCK];memset(a,0x34,BLOCK);
 for(int i=0;i<3;i++)add_audio(&s,a,BLOCK);
 assert(s.recording.n==(second?3*BLOCK:0));s.stop=true;
 failbatch=fail_batch;faillive=fail_live;send_count=commits=read_count=batches=closing=ws_sent=0;
 transcribe(&s);
 assert(s.success&&w_equal(s.result,expected));assert(batches==(int)second);
 if(!fail_live)assert(commits==1&&send_count==4);
 assert(s.fallback==fail_batch);
 free(s.result);drop(&s.recording);drop(&s.stable);drop(&s.draft);
}
int main(void){
 Shortcut k;assert(parse_shortcut(L"Ctrl+Alt+F8",&k)&&k.mods==3&&k.key==0x77);
 assert(parse_shortcut(L"Win + Shift + Space",&k)&&k.mods==12&&k.key==32);
 assert(!parse_shortcut(L"Alt+F12",&k)&&!parse_shortcut(L"Ctrl+A+B",&k)&&!parse_shortcut(L"A",&k));
 Buf b={0};assert(field("{\"words\":[{\"text\":\"wrong\"}],\"text\":\"ol\\u00e1 \\ud83c\\udf0e\"}","text",&b));
 assert(!strcmp(b.data,"olá 🌎"));drop(&b);
 session_test(false,false,false,L"Live words.");
 session_test(true,false,false,L"Second pass.");
 session_test(true,true,false,L"Live words.");
 session_test(true,false,true,L"Second pass.");
 puts("Passed shortcut parsing, Unicode JSON, live and final transcript selection, both API requests, real WAV payload, batch failure and live failure fallback.");
}
