// UTF-8 buffers and JSON string extraction used by both speech endpoints.
typedef struct { char *data; size_t n,cap; } Buf;
static bool add(Buf *b,const void *p,size_t n){
    if(n>0x70000000 || b->n>0x70000000-n)return false;
    size_t need=b->n+n+1;
    if(need>b->cap){
        size_t cap=b->cap*2+256;if(cap<need)cap=need;
        char *s=realloc(b->data,cap);if(!s)return false;
        b->data=s;b->cap=cap;
    }
    if(n)memcpy(b->data+b->n,p,n);
    b->n+=n;b->data[b->n]=0;return true;
}
static bool cat(Buf *b,const char *s){return add(b,s,strlen(s));}
static void clear(Buf *b){b->n=0;if(b->data)b->data[0]=0;}
static void drop(Buf *b){free(b->data);*b=(Buf){0};}
static int hex4(const char *s){int r=0;for(int i=0;i<4;i++){int x=*s++;
    if(x>='0'&&x<='9')x-='0';else if((x|32)>='a'&&(x|32)<='f')x=(x|32)-'a'+10;else return -1;r=r*16+x;}return r;}
static bool utf8(Buf*b,unsigned v){
    char x[4];int n;
    if(v<128){x[0]=v;n=1;}else if(v<2048){x[0]=192|(v>>6);x[1]=128|(v&63);n=2;}
    else if(v<65536){x[0]=224|(v>>12);x[1]=128|(v>>6&63);x[2]=128|(v&63);n=3;}
    else{x[0]=240|(v>>18);x[1]=128|(v>>12&63);x[2]=128|(v>>6&63);x[3]=128|(v&63);n=4;}return add(b,x,n);
}
static const char *stringval(const char*p,Buf*out){
    if(*p++!='"')return NULL;
    while(*p && *p!='"'){
        if(*p!='\\'){if(out&&!add(out,p,1))return NULL;p++;continue;}
        unsigned k=(unsigned char)*++p;if(!k)return NULL;p++;
        if(k=='u'){int x=hex4(p);if(x<0)return NULL;p+=4;
            if(x>=0xd800&&x<=0xdbff){if(p[0]!='\\'||p[1]!='u')return NULL;int y=hex4(p+2);
                if(y<0xdc00||y>0xdfff)return NULL;x=65536+((x-0xd800)<<10)+(y-0xdc00);p+=6;}
            if(out&&!utf8(out,x))return NULL;
        }else{char c=k=='n'?'\n':k=='r'?'\r':k=='t'?'\t':k=='b'?'\b':k=='f'?'\f':(char)k;
            if(out&&!add(out,&c,1))return NULL;}
    }return *p=='"'?p+1:NULL;
}
static const char *ws(const char*p){while(*p&&((unsigned char)*p)<=32)p++;return p;}
static bool field(const char *json,const char *key,Buf*out){
    const char*p=ws(json);int depth=0;clear(out);
    while(*p){if(*p=='"'){const char*start=p;const char*end=stringval(p,NULL);if(!end)return false;p=ws(end);
            if(depth==1&&*p==':'&&(size_t)(end-start-2)==strlen(key)&&!memcmp(start+1,key,strlen(key)))
                return stringval(ws(p+1),out)!=NULL;
        }else{if(*p=='{'||*p=='[')depth++;if(*p=='}'||*p==']')depth--;p++;}}
    return false;
}
static bool append_segment(Buf*b,const char*s){
    while(*s==' ')s++;if(!*s)return true;
    if(b->n && b->data[b->n-1]!=' ' && *s!='.' && *s!=',' && *s!='!' && *s!='?' && *s!=':' && *s!=';')
        if(!cat(b," "))return false;
    return cat(b,s);
}
typedef struct {unsigned key,mods;} Shortcut;
static bool token(S s,int n,S match){
    int i=0;for(;i<n&&match[i];i++){W c=s[i];if(c>='a'&&c<='z')c-=32;if(c!=match[i])return false;}
    return i==n&&!match[i];
}
static bool parse_shortcut(S s,Shortcut*out){
    Shortcut v={0};while(*s){while(*s==' ')s++;S p=s;while(*s&&*s!='+')s++;
        S e=s;while(e>p&&e[-1]==' ')e--;int n=(int)(e-p);unsigned m=0,k=0;
        if(token(p,n,L"CTRL"))m=2;else if(token(p,n,L"ALT"))m=1;else if(token(p,n,L"SHIFT"))m=4;
        else if(token(p,n,L"WIN"))m=8;else if(token(p,n,L"SPACE"))k=32;
        else if(n==1&&((p[0]>='0'&&p[0]<='9')||((p[0]|32)>='a'&&(p[0]|32)<='z')))k=p[0]>='a'?p[0]-32:p[0];
        else if(n>=2&&n<=3&&(p[0]|32)=='f'){
            int f=0;for(int i=1;i<n;i++){if(p[i]<'0'||p[i]>'9')return false;f=f*10+p[i]-'0';}
            if(f>=1&&f<=24)k=0x6f+f;else return false;
        }else return false;
        if(m){if(v.mods&m)return false;v.mods|=m;}else{if(v.key)return false;v.key=k;}
        if(*s=='+'){s++;if(!*s)return false;}
    }
    if(!v.key||!v.mods||v.key==0x7b)return false; // F12 is reserved by Windows.
    *out=v;return true;
}
