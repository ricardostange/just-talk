// Local phrase segmentation for 100 ms, 16 kHz mono PCM frames.
enum { LOCAL_LEAD=3, LOCAL_PAUSE=15, LOCAL_PAD=2, LOCAL_MAX=250, LOCAL_QUEUE=5 };
typedef struct { const char *data; size_t len; } Clip;
typedef struct {
    double noise;
    unsigned loud,quiet,lead_count;
    size_t len,quiet_bytes,lead_len[LOCAL_LEAD];
    char lead[LOCAL_LEAD][BLOCK],pcm[LOCAL_MAX*BLOCK];
} VoiceGate;

static Clip gate_flush(VoiceGate *g){
    size_t trim=g->quiet_bytes>LOCAL_PAD*BLOCK?g->quiet_bytes-LOCAL_PAD*BLOCK:0;
    Clip clip={g->pcm,g->len-trim};
    g->len=g->quiet_bytes=0;g->loud=g->quiet=0;
    return clip;
}
static void gate_append(VoiceGate *g,const char *pcm,size_t n){
    memcpy(g->pcm+g->len,pcm,n);g->len+=n;
}
static Clip gate_feed(VoiceGate *g,const char *pcm,size_t n,bool *activity){
    uint64_t squares=0;
    for(size_t i=0;i<n;i+=2){
        const unsigned char *p=(const unsigned char*)pcm+i;
        int v=(int16_t)((unsigned)p[0]|(unsigned)p[1]<<8);
        squares+=(unsigned)(v*v);
    }
    double rms=sqrt((double)squares/(n/2)), threshold=g->noise*3;
    bool voiced=rms>(threshold>125?threshold:125);
    if(!voiced)g->noise=g->noise*0.95+rms*0.05;
    g->loud=voiced?g->loud+1:0;*activity=false;
    if(!g->len){
        if(g->lead_count==LOCAL_LEAD){
            memmove(g->lead,g->lead+1,(LOCAL_LEAD-1)*BLOCK);
            memmove(g->lead_len,g->lead_len+1,(LOCAL_LEAD-1)*sizeof(size_t));
            g->lead_count--;
        }
        unsigned slot=g->lead_count++;
        memcpy(g->lead[slot],pcm,n);g->lead_len[slot]=n;
        if(g->loud<2)return (Clip){0};
        for(unsigned i=0;i<g->lead_count;i++)gate_append(g,g->lead[i],g->lead_len[i]);
        g->lead_count=0;
    }else gate_append(g,pcm,n);
    if(voiced){g->quiet=0;g->quiet_bytes=0;*activity=true;}
    else{g->quiet++;g->quiet_bytes+=n;}
    // Flush before a subsequent audio frame could exceed the backing buffer.
    if(g->quiet>=LOCAL_PAUSE||g->len>sizeof g->pcm-BLOCK)return gate_flush(g);
    return (Clip){0};
}
