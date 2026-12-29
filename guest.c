// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <emulibc.h>
#include <waterbox_slots.h>
#define WBX_WINDOWS_IMPLEMENTATION
#include <waterbox_windows.h>
#include "game_manifest.h"
#include "launcher_font.h"
#define XXH_INLINE_ALL
#include "xxhash.h"
#include "disc.h"

static Image dvd;
static uint32_t sectors[NGB_MANIFEST_COUNT];
static uint8_t *ram,*xbe;
static const char *error;
static char detail[512];
static int folders;
static uint64_t length;

static int index_dir(uint32_t sector, uint32_t size, const char *prefix, int depth) {
    if (depth > 12 || ++folders > 1024 || size > (1u<<20)) return 0;
    for (unsigned base=0; base<size; base+=SECTOR) {
        uint8_t block[SECTOR];
        unsigned end=size-base < SECTOR ? size-base : SECTOR;
        if (read_at(&dvd,(uint64_t)sector+base/SECTOR,block,end)) return 0;
        for (unsigned pos=0; pos+14<=end;) {
            uint8_t *e=block+pos;
            unsigned n=e[13];
            if (le32(e)==UINT32_MAX || !n) break;
            if (pos+14+n>end || memchr(e+14,0,n) || memchr(e+14,'/',n)) return 0;
            uint32_t sec=le32(e+4), bytes=le32(e+8);
            if (dvd.base+(uint64_t)sec*SECTOR+bytes>length) return 0;
            char path[512];
            if (snprintf(path,sizeof path,"%s%s%.*s",prefix,*prefix?"/":"",n,e+14)>=sizeof path) return 0;
            if (e[12]&16) {
                if (!index_dir(sec,bytes,path,depth+1)) return 0;
            } else if (!ascii_strcasecmp(path,"default.xbe")) {
                if (dvd.xbe_size) return 0;
                dvd.xbe_sector=sec;
                dvd.xbe_size=bytes;
            } else {
                int i=manifest_find(path);
                if (i>=0) {
                    if (dvd.seen[i] || bytes!=s_game_manifest[i].size) return 0;
                    dvd.seen[i]=1;
                    sectors[i]=sec;
                }
            }
            pos+=(14+n+3)&~3u;
        }
    }
    return 1;
}

int disc_index(const char *name) {return manifest_find(name);}
uint32_t disc_length(int index) {
    return (unsigned)index<NGB_MANIFEST_COUNT?s_game_manifest[index].size:0;
}
int read_asset(int i,uint32_t offset,void *buf,size_t size) {
    if ((unsigned)i>=NGB_MANIFEST_COUNT || !dvd.seen[i]) return 0;
    uint32_t len=s_game_manifest[i].size;
    if (offset>len || size>len-offset) return 0;
    uint64_t addr=dvd.base+(uint64_t)sectors[i]*SECTOR+offset;
    return !fseeko(dvd.f,addr,SEEK_SET) && fread(buf,1,size,dvd.f)==size;
}

static int verify_asset(int i) {
    uint8_t buf[8192];
    uint32_t n=s_game_manifest[i].size;
    if (n<=sizeof buf) {
        if (!read_asset(i,0,buf,n)) return 0;
    } else {
        if (!read_asset(i,0,buf,4096) || !read_asset(i,n-4096,buf+4096,4096)) return 0;
        n=sizeof buf;
    }
    return XXH64(buf,n,0)==s_game_manifest[i].edge_xxh64;
}

#define RAM_SIZE (64u<<20)
static int load_xbe(void) {
    if (dvd.xbe_size!=NGB_XBE_SIZE) return 0;
    uint8_t *b=malloc(NGB_XBE_SIZE);
    if (!b) return 0;
    int ok=0;
    if (read_at(&dvd,dvd.xbe_sector,b,NGB_XBE_SIZE)) goto done;
    uint32_t base=le32(b+0x104), header=le32(b+0x108);
    uint32_t table=le32(b+0x120)-base, cert=le32(b+0x118)-base;
    if (base!=0x10000 || header>4096 || table+16ull*56>header || cert+12ull>header ||
        le32(b+cert+8)!=0x5443000d || le32(b+0x11c)!=16 ||
        check_xbe_buf(b,NGB_XBE_SIZE,"default.xbe")) goto done;
    ram=calloc(1,RAM_SIZE+16);
    if (!ram) goto done;
    memcpy(ram+base,b,header);
    uint32_t last=base+header;
    for (int i=0;i<16;i++) {
        uint8_t *s=b+table+56*i;
        uint32_t va=le32(s+4), vs=le32(s+8), raw=le32(s+12), n=le32(s+16);
        if (va<last || va>RAM_SIZE || vs>RAM_SIZE-va || n>vs ||
            raw>NGB_XBE_SIZE || n>NGB_XBE_SIZE-raw) goto done;
        if (le32(s)&2) memcpy(ram+va,b+raw,n);
        last=va+vs;
    }
    ok=1;
done:
    if (ok) xbe=b; else free(b);
    return ok;
}

int section_ref(uint32_t address,int load) {
    uint32_t table=le32(xbe+0x120);
    if (address-table>=16*56 || (address-table)%56) return 0;
    const uint8_t *s=xbe+address-0x10000;
    uint32_t count=le32(ram+address+24);
    if (load && !count && !(le32(s)&2))
        memcpy(ram+le32(s+4),xbe+le32(s+12),le32(s+16));
    if (load) count++;
    else if (count) count--;
    memcpy(ram+address+24,&count,4);
    return 1;
}
#define W 960
#define H 540
static uint32_t screen[H][W];
static void line(int y,const char *s,uint32_t color) {
    int x=64;
    while (*s && x<W-32) {
        unsigned c=(unsigned char)*s++-32;
        if (c>=95) continue;
        int w=launcher_font_w[c];
        const uint8_t *p=launcher_font_px+launcher_font_off[c];
        for (int j=0;j<32;j++) for (int i=0;i<w;i++)
            if (*p++>=96) screen[y+j][x+i]=color;
        x+=w;
    }
}

ECL_EXPORT const char *GetLoadError(void) {return error;}
ECL_EXPORT int Init(void) {
    char name[1024]="rom";
    error="Cannot open Xbox ISO";
    if (wbx_slot_count("disc") && !wbx_slot_name("disc",0,name,sizeof name)) return 0;
    dvd.f=fopen(name,"rb");
    if (!dvd.f || fseeko(dvd.f,0,SEEK_END) || ftello(dvd.f)<0) return 0;
    length=ftello(dvd.f);
    uint8_t desc[SECTOR];
    error="Invalid Xbox XDVDFS partition";
    size_t i=0;
    for (;i<sizeof BASES/sizeof *BASES;i++) {
        dvd.base=BASES[i];
        if (!read_at(&dvd,32,desc,sizeof desc) && !memcmp(desc,XDVDFS_MAGIC,20)) break;
    }
    if (i==sizeof BASES/sizeof *BASES) return 0;
    error="Invalid directory or unexpected file size";
    if (!index_dir(le32(desc+20),le32(desc+24),"",0)) return 0;
    error="Expected Ninja Gaiden Black USA default.xbe (5443000D)";
    if (!load_xbe()) return 0;
    for (int j=0;j<NGB_MANIFEST_COUNT;j++) if (!verify_asset(j)) {
        snprintf(detail,sizeof detail,"Missing or incompatible data: %s",s_game_manifest[j].path);
        error=detail;
        return 0;
    }
    extern int import_saves(void);
    error="Invalid or damaged Ninja Gaiden Black save (5443000D.ngbs)";
    if (!import_saves()) return 0;
    error=NULL;
    for (int y=0;y<H;y++) for (int x=0;x<W;x++)
        screen[y][x]=(y>=138 && y<142)?0xffdc443d:0xff121620;
    line(60,"NINJA GAIDEN BLACK    /    USA    5443000D",0xffffffff);
    line(190,"XDVDFS    /    default.xbe verified",0xff87dfbc);
    snprintf(detail,sizeof detail,"%d files checked (size and edge hashes)",NGB_MANIFEST_COUNT);
    line(240,detail,0xffdddddd);
    line(290,"64 MiB Xbox RAM    /    preload sections mapped",0xffdddddd);
    line(420,"Waiting for the first Vulkan frame.",0xffffb48b);
    return 1;
}
static uint8_t buttons[14];
static int16_t sticks[4];
ECL_EXPORT void SetAxis(int index,int value) {
    if ((unsigned)index<4) sticks[index]=value<-32767?-32767:value>32767?32767:value;
}
ECL_EXPORT void SetButton(int index,int down) {
    if ((unsigned)index<14) buttons[index]=!!down;
}
// Feed the XInput report just before the title computes presses and repeats.
void poll_pad(void) {
    uint8_t *report=ram+0xd21780+0x1d;
    ram[0xd21980]|=1;
    report[0]=buttons[0]|buttons[1]<<1|buttons[2]<<2|buttons[3]<<3|buttons[10]<<4|buttons[11]<<5;
    if(report[0] || buttons[4]) fprintf(stderr,"Pad %02x A %d\n",report[0],buttons[4]);
    report[1]=0; memcpy(report+10,sticks,sizeof sticks);
    for(int i=0;i<8;i++) report[i+2]=buttons[i<6?4+i:6+i]?255:0;
}
extern const char *boot(uint8_t *memory);
extern void ngb_ctx_switch(void **save,void *load);
static void *host_sp,*game_sp;
static int stopped;
static int16_t samples[1600];
extern void ngb_mix(int16_t *samples);
static _Alignas(16) uint64_t game_stack[1024*1024];
static unsigned swaps;
void frame_boundary(void) {
    if (++swaps<=8 || !(swaps%120)) fprintf(stderr,"NGB swap %u\n",swaps);
    ngb_ctx_switch(&game_sp,host_sp);
}
static void run_game(void) {
    fprintf(stderr,"NGB game stack active\n");
    const char *report=boot(ram);
    fprintf(stderr,"NGB boot: %s\n",report);
    extern const char *video_info(void);
    line(470,video_info(),0xff87dfbc);
    line(360,report,0xfff0ac88);
    stopped=1;
    ngb_ctx_switch(&game_sp,host_sp);
    abort();
}
ECL_EXPORT void FrameAdvance(uint64_t frame) {
    if (stopped) {memset(samples,0,sizeof samples);return;}
    if (!game_sp) {
        fprintf(stderr,"NGB preparing stack\n");
        for (size_t i=0;i<sizeof game_stack;i+=4096)
            ((volatile uint8_t*)game_stack)[i]=0;
        uint64_t *sp=game_stack+1024*1024-9;
        sp[0]=0x037f00001f80ull;
        sp[7]=(uintptr_t)run_game;
        game_sp=sp;
    }

    extern void ngb_check_context(void);
    ngb_check_context();
    ngb_ctx_switch(&host_sp,game_sp);
    ngb_mix(samples);
    static int audible;
    if (!audible) for (int i=0;i<1600;i++) if (samples[i]>16 || samples[i]<-16) {
        audible=1;
        fprintf(stderr,"NGB stereo PCM active at frame %u\n",swaps);
        break;
    }

}
ECL_EXPORT uint32_t *GetVideoBgra(void) {return screen[0];}
ECL_EXPORT int GetVideoWidth(void) {return W;}
ECL_EXPORT int GetVideoHeight(void) {return H;}
ECL_EXPORT int16_t *GetAudio(void) {return samples;}
ECL_EXPORT int GetAudioSampleCount(void) {return 800;}
ECL_EXPORT int GetMemoryDomainCount(void) {return 1;}
ECL_EXPORT const char *GetMemoryDomainName(int i) {return i?NULL:"RAM";}
ECL_EXPORT uint8_t *GetMemoryDomainPtr(int i) {return i?NULL:ram;}
ECL_EXPORT int64_t GetMemoryDomainSize(int i) {return i?0:RAM_SIZE;}
ECL_EXPORT int GetMemoryDomainWritable(int i) {return 0;}








void ngb_frame(uint32_t *src,unsigned w,unsigned h) {
    if (!w || !h) return;
    static unsigned copies; if (copies++<8) fprintf(stderr,"NGB frame %u x %u\n",w,h);
    unsigned width=(w==720 && h==480)?W:w*H/h;
    if (width>W) width=W;
    static unsigned map[W], lastW, lastWidth;
    if (width!=lastWidth || w!=lastW) {
        for (unsigned x=0;x<width;x++) map[x]=x*w/width;
        lastWidth=width;
        lastW=w;
    }
    if (width<W) memset(screen,0,sizeof screen);
    for (unsigned y=0;y<H;y++) {
        uint32_t *row=src+(y*h/H)*w;
        uint32_t *dst=screen[y]+(W-width)/2;
        for(unsigned x=0;x<width;x++) dst[x]=row[map[x]]|0xff000000u;
    }
}
