// SPDX-License-Identifier: GPL-3.0-or-later
// Only the two title volumes enter the portable image. Never store Z: or DVD data.
#define SAVE_FIRST 256
#define SAVE_COUNT 96
#define SAVE_LIMIT (512u*1024)
#define SAVE_END (SAVE_FIRST+SAVE_COUNT)
static unsigned char save_bytes[SAVE_COUNT][SAVE_LIMIT];
static uint8_t folder[SAVE_END];
static unsigned char *contents(unsigned id) {
    return id<SAVE_FIRST?scratch[id].data:save_bytes[id-SAVE_FIRST];
}
static unsigned capacity(unsigned id) {return id<SAVE_FIRST?TEMP_SIZE:SAVE_LIMIT;}
static int volume(const char *s) {
    if (!s[0] || s[1]!=':' || s[2]!='/') return 0;
    return (s[0]=='U'||s[0]=='u')?1:(s[0]=='T'||s[0]=='t')?2:0;
}
static int valid_name(const char *s) {
    if (!volume(s) || !s[3]) return 0;
    for (s+=3;*s;) {
        const char *end=strchr(s,'/');
        size_t n=end?(size_t)(end-s):strlen(s);
        if (!n || (n==1 && *s=='.') || (n==2 && !memcmp(s,"..",2))) return 0;
        for(size_t i=0;i<n;i++) if ((unsigned char)s[i]<32 || s[i]==':' || s[i]=='\\') return 0;
        if (!end) return 1;
        s=end+1;
    }
    return 0;
}
static int lookup_save(const char *name) {
    for(int i=SAVE_FIRST;i<SAVE_END;i++)
        if(!strcasecmp(scratch[i].name,name)) return i;
    return -1;
}
// Little-endian x86_64. Header, then length-prefixed records in slot order.
// Only the serialized view is invisible. Actual files roll back with the guest.
#define IMAGE_SIZE (16+SAVE_COUNT*(8+511+SAVE_LIMIT))
#ifdef CHIMERA_GUEST
static unsigned char *image;
#else
static unsigned char image[IMAGE_SIZE];
#endif
static uint32_t checksum(const unsigned char *p,size_t n) {
    uint32_t h=2166136261u;
    while(n--) h=(h^*p++)*16777619u;
    return h;
}
static size_t pack_saves(void) {
    size_t at=16;
    for(int i=SAVE_FIRST;i<SAVE_END;i++) if(scratch[i].name[0]) {
        uint32_t n=strlen(scratch[i].name), size=scratch[i].size;
        uint32_t tag=n|(folder[i]?0x80000000u:0);
        memcpy(image+at,&tag,4);
        memcpy(image+at+4,&size,4);
        memcpy(image+at+8,scratch[i].name,n);
        memcpy(image+at+8+n,contents(i),size);
        at+=8+n+size;
    }
    if(at==16) return 0;
    memcpy(image,"NGB5443000D1",12);
    uint32_t sum=checksum(image+16,at-16);
    memcpy(image+12,&sum,4);
    return at;
}
// Called once before sealing. Any invalid record aborts the entire Init.
static int unpack_saves(size_t len) {
    if(len<=16 || len>IMAGE_SIZE || memcmp(image,"NGB5443000D1",12)) return 0;
    uint32_t sum;
    memcpy(&sum,image+12,4);
    if(sum!=checksum(image+16,len-16)) return 0;
    size_t at=16;
    for(int i=SAVE_FIRST;at<len;i++) {
        if(i==SAVE_END || len-at<8) return 0;
        uint32_t n,size;
        memcpy(&n,image+at,4);
        memcpy(&size,image+at+4,4);
        folder[i]=n>>31;
        n&=0x7fffffffu;
        at+=8;
        if(!n || n>=512 || size>SAVE_LIMIT || (folder[i] && size) ||
           len-at<n+size || memchr(image+at,0,n)) return 0;
        char name[512]={0};
        memcpy(name,image+at,n);
        if(!valid_name(name) || lookup_save(name)>=0) return 0;
        strcpy(scratch[i].name,name);
        scratch[i].size=size;
        memcpy(contents(i),image+at+n,size);
        at+=n+size;
    }
    return 1;
}
