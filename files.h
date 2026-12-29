// SPDX-License-Identifier: GPL-3.0-or-later
// Guest handles address manifest entries only. No Xbox path reaches host fopen.
extern int disc_index(const char *);
extern uint32_t disc_length(int);
extern int read_asset(int,uint32_t,void *,size_t);

static const char *folders[]={"","movie/","Media/","Media/Fonts/"};
#define FILE_BASE 0x4000u
#define FILE_COUNT 512
typedef struct {int used,index; uint32_t pos;} File;
static File descriptors[FILE_COUNT];
// First 256 entries are volatile. Title files have a separate quota.
#define TEMP_BASE 10000
#define TEMP_SIZE 65536
static struct {char name[512]; uint32_t size; uint8_t data[TEMP_SIZE];} scratch[352];
#include "saves.h"
#include "save_api.h"
#include "disk.h"
// Raw volumes store only touched blocks. No multi-gigabyte backing file.
static uint8_t *blocks[6][0x465400/128+1];
static int block_io(unsigned id,unsigned pos,uint8_t *buf,unsigned n,int write) {
    while (n) {
        unsigned page=pos/TEMP_SIZE,off=pos%TEMP_SIZE;
        unsigned take=n<TEMP_SIZE-off?n:TEMP_SIZE-off;
        if (page>=sizeof blocks[0]/sizeof blocks[0][0]) return 0;
        uint8_t *p=blocks[id][page];
        if (write) {
            if (!p) blocks[id][page]=p=calloc(1,TEMP_SIZE);
            if (!p) return 0;
            memcpy(p+off,buf,take);
        } else if (p) memcpy(buf,p+off,take);
        else memset(buf,0,take);
        pos+=take;
        buf+=take;
        n-=take;
    }
    return 1;
}
static void init_partitions(void) {
    for (unsigned i=0;i<6;i++) {
        snprintf(scratch[i].name,sizeof scratch[i].name,"Device/Harddisk0/Partition%u",i);
        blocks[i][0]=scratch[i].data;
        scratch[i].size=i==0?TEMP_SIZE:(i==1?0x465400u:i==2?0xfa000u:0x177000u)*512;
    }
    partition_table(scratch[0].data+0x800);
}
static unsigned file_length(int i) {
    return i>=TEMP_BASE?scratch[i-TEMP_BASE].size:disc_length(i);
}
static File *file_for(uint32_t handle) {
    unsigned i=handle-FILE_BASE;
    return i<FILE_COUNT && descriptors[i].used?&descriptors[i]:NULL;
}
static void complete_io(uint32_t io,uint32_t code,uint32_t bytes,unsigned count) {
    if (code && code!=0x80000006) fprintf(stderr,"IO status=%08x bytes=%u\n",code,bytes);
    if (io) {
        MEM32(io)=code;
        MEM32(io+4)=bytes;
    }
    finish(code,count);
}
static void open_file(int create) {
    unsigned count=create?9:6;
    uint32_t out=arg(0),obj=arg(2),io=arg(3),options=arg(count-1);
    char path[512];
    if (!obj || !out || !read_string(MEM32(obj+4),path,sizeof path))
        return complete_io(io,0xc000000d,0,count);
    for (char *p=path;*p;p++) if (*p=='\\') *p='/';
    char *rel=path;
    if (!strncasecmp(rel,"/?" "?/",4)) rel+=4;
    if (!strncasecmp(rel,"/Device/CdRom0",14)) rel+=14;
    if (!strncasecmp(rel,"D:",2)) rel+=2;
    while (*rel=='/') rel++;
    if (volume(rel)) {
        size_t n=strlen(rel);
        while(n>3 && rel[n-1]=='/') rel[--n]=0;
        if(n>3 && !valid_name(rel)) return complete_io(io,0xc000000d,0,count);
    }
    fprintf(stderr,"Open %s options=%x\n",rel,options);
    int index=disc_index(rel);
    if ((options&1) && (!*rel || !strncasecmp(rel,"Device/Harddisk0/Partition",26) ||
                        (rel[1]==':' && (!rel[2] || !strcmp(rel+2,"/"))))) index=-2;
    if (index==-2 && *rel) index=-6; // utility volumes are not the disc root
    if (index==-6 && (rel[0]=='Z'||rel[0]=='z')) index=-7;
    if (options&1) for (unsigned j=1;j<4;j++) {
        size_t len=strlen(folders[j])-1;
        if (!strncasecmp(rel,folders[j],len) && (!rel[len] || !strcmp(rel+len,"/"))) index=-2-(int)j;
    }
    unsigned info=1;
    if (index==-6 && volume(rel)) index=-7-volume(rel);
    if (index==-1 && volume(rel)) {
        unsigned mode=create?arg(7):1;
        int id=lookup_save(rel);
        if(id<0) {
            if(mode==1 || mode==4) return complete_io(io,0xc0000034,0,count);
            for(id=SAVE_FIRST;id<SAVE_END && scratch[id].name[0];id++);
            if(id==SAVE_END) return complete_io(io,0xc000007f,0,count);
            strcpy(scratch[id].name,rel);
            scratch[id].size=0;
            folder[id]=options&1;
            info=2;
        } else {
            if(mode==2) return complete_io(io,0xc0000035,0,count);
            if((options&1) && !folder[id]) return complete_io(io,0xc0000103,0,count);
            if((options&64) && folder[id]) return complete_io(io,0xc00000ba,0,count);
            if(!mode || mode>=4) {scratch[id].size=0;info=3;}
        }
        index=folder[id]?-100-id:TEMP_BASE+id;
    }
    if (index==-1 && (!strncasecmp(rel,"Device/Harddisk0/Partition",26) ||
        (*rel && rel[1]==':' && strchr("TtUuZz",*rel)))) {
        unsigned mode=create?arg(7):1;
        for (int i=0;i<256;i++) {
            if (scratch[i].name[0] && !strcasecmp(scratch[i].name,rel)) {
                if (mode==2) return complete_io(io,0xc0000035,0,count);
                if (!mode || mode>=4) {scratch[i].size=0;info=3;}
                index=TEMP_BASE+i;
                break;
            }
            if (!scratch[i].name[0] && mode!=1 && mode!=4) {
                strcpy(scratch[i].name,rel);
                index=TEMP_BASE+i;
                info=2;
                break;
            }
        }
    }
    if (index==-1) return complete_io(io,0xc0000034,0,count);
    for (unsigned i=0;i<FILE_COUNT;i++) if (!descriptors[i].used) {
        descriptors[i]=(File){1,index,0};
        MEM32(out)=FILE_BASE+i;
        return complete_io(io,0,info,count);
    }
    complete_io(io,0xc0000017,0,count);
}
static void nt_delete(void) {
    char path[512];
    if(!arg(0) || !read_string(MEM32(arg(0)+4),path,sizeof path)) return finish(0xc000000d,1);
    for(char *p=path;*p;p++) if(*p=='\\') *p='/';
    char *rel=path;
    if(!strncasecmp(rel,"/?" "?/",4)) rel+=4;
    int id=volume(rel)?lookup_save(rel):-1;
    if(id<0) return finish(0xc0000034,1);
    size_t len=strlen(rel);
    for(int i=SAVE_FIRST;i<SAVE_END;i++)
        if(!strncasecmp(scratch[i].name,rel,len) && scratch[i].name[len]=='/') return finish(0xc0000101,1);
    for(int i=0;i<FILE_COUNT;i++) if(descriptors[i].used &&
       (descriptors[i].index==TEMP_BASE+id || descriptors[i].index==-100-id)) return finish(0xc0000043,1);
    scratch[id].name[0]=0;
    scratch[id].size=folder[id]=0;
    finish(0,1);
}
static void nt_open(void) {open_file(0);}
static void nt_create(void) {open_file(1);}
static void nt_close(void) {
    if (arg(0)-BASE<count) {tasks[arg(0)-BASE].closed=1;return finish(0,1);}
    if (arg(0)-0x6000<128) {events[arg(0)-0x6000].valid=0;return finish(0,1);}
    if (arg(0)-0x5000u<16) return finish(0,1);
    File *f=file_for(arg(0));
    if (!f) return finish(0xc0000008,1);
    f->used=0;
    finish(0,1);
}
// The installer writes identical chunks from DVD into Z:. Store the verified
// length and read them back from the mounted ISO instead of duplicating GBs.
static int cached_asset(unsigned id) {
    const char *s=scratch[id].name;
    return !strncasecmp(s,"Z:/",3)?disc_index(s+3):-1;
}
// Preserve the last immutable DVD chunk to verify a matching Z: write
// without seeking the disc again. Always compare the actual write buffer.
static struct {int source; unsigned pos,n; uint8_t data[512*1024];} recent;
static void nt_read(void) {
    File *f=file_for(arg(0));
    uint32_t io=arg(4),buf=arg(5),n=arg(6),offset=arg(7);
    if (!f || f->index<0) return complete_io(io,0xc0000008,0,8);
    if (arg(2)) halt_at("Read APC",arg(0));
    if (arg(1)) {extern int xbox_guest_set_event(uint32_t); if (!xbox_guest_set_event(arg(1))) halt_at("Read event",arg(1));}
    uint32_t pos=offset?MEM32(offset):f->pos;
    if (pos==0xfffffffe) pos=f->pos;
    unsigned length=file_length(f->index);
    if (pos>=length) return complete_io(io,0xc0000011,0,8);
    if (n>length-pos) n=length-pos;
    if ((uint64_t)buf+n>0x4000000) return complete_io(io,0xc000000d,0,8);
    if (f->index>=TEMP_BASE && f->index<TEMP_BASE+6) {
        if (!block_io(f->index-TEMP_BASE,pos,(void*)XBOX_PTR(buf),n,0))
            return complete_io(io,0xc000000d,0,8);
    } else if (f->index>=TEMP_BASE && cached_asset(f->index-TEMP_BASE)>=0) {
        if(!read_asset(cached_asset(f->index-TEMP_BASE),pos,(void*)XBOX_PTR(buf),n))
            return complete_io(io,0xc000000d,0,8);
    } else if (f->index>=TEMP_BASE)
        memcpy((void*)XBOX_PTR(buf),contents(f->index-TEMP_BASE)+pos,n);
    else if (!read_asset(f->index,pos,(void*)XBOX_PTR(buf),n))
        return complete_io(io,0xc000000d,0,8);
    if (f->index<TEMP_BASE && n && n<=sizeof recent.data) {
        recent.source=f->index;
        recent.pos=pos;
        recent.n=n;
        memcpy(recent.data,(void*)XBOX_PTR(buf),n);
    }
    f->pos=pos+n;
    complete_io(io,0,n,8);
}
static void nt_volume(void) {
    File *f=file_for(arg(0));
    uint32_t io=arg(1),p=arg(2);
    if (!f) return complete_io(io,0xc0000008,0,5);
    fprintf(stderr,"File query %u length %u\n",arg(4),arg(3));
    if (arg(4)!=3 || arg(3)<24) return complete_io(io,0xc0000003,0,5);
    MEM32(p)=524288;
    MEM32(p+4)=0;
    MEM32(p+8)=262144;
    MEM32(p+12)=0;
    MEM32(p+16)=32;
    MEM32(p+20)=512;
    complete_io(io,0,24,5);
}
static void nt_information(void) {
    File *f=file_for(arg(0));
    uint32_t io=arg(1),p=arg(2);
    if (!f) return complete_io(io,0xc0000008,0,5);
    fprintf(stderr,"File query %u length %u\n",arg(4),arg(3));
    if ((arg(4)==34 && arg(3)>=56) || (arg(4)==4 && arg(3)>=40)) {
        unsigned bytes=arg(4)==4?40:56;
        unsigned n=f->index<0?0:file_length(f->index);
        for (unsigned i=0;i<bytes;i+=4) MEM32(p+i)=0;
        if (bytes==56) {
            MEM32(p+32)=(n+2047)&~2047u;
            MEM32(p+40)=n;
        }
        MEM32(p+bytes-8)=f->index<0?0x10:0x80;
        return complete_io(io,0,bytes,5);
    }
    if (arg(4)==14 && arg(3)>=8) {
        MEM32(p)=f->pos;
        MEM32(p+4)=0;
        return complete_io(io,0,8,5);
    }
    if (arg(4)!=5 || arg(3)<24) return complete_io(io,0xc0000003,0,5);
    uint32_t n=f->index<0?0:file_length(f->index);
    MEM32(p)=(n+2047)&~2047u;
    MEM32(p+4)=MEM32(p+12)=0;
    MEM32(p+8)=n;
    MEM32(p+16)=1;
    MEM32(p+20)=f->index<0?256:0;
    complete_io(io,0,24,5);
}




static void nt_write(void) {
    File *f=file_for(arg(0));
    unsigned io=arg(4),buf=arg(5),n=arg(6),off=arg(7);
    if (!f || f->index<TEMP_BASE) return complete_io(io,0xc0000022,0,8);
    unsigned id=f->index-TEMP_BASE;
    uint32_t pos=off?MEM32(off):f->pos;
    if (pos==UINT32_MAX) pos=scratch[id].size;
    if (pos==0xfffffffe) pos=f->pos;
    if (id<6) {
        if ((uint64_t)pos+n>scratch[id].size || (uint64_t)buf+n>0x4000000 ||
            !block_io(id,pos,(void*)XBOX_PTR(buf),n,1))
            return complete_io(io,0xc000007f,0,8);
        f->pos=pos+n;
        return complete_io(io,0,n,8);
    }
    int source=cached_asset(id);
    if (source>=0) {
        if ((uint64_t)buf+n>0x4000000 || (uint64_t)pos+n>disc_length(source) || pos>scratch[id].size)
            return complete_io(io,0xc000000d,0,8);
        if(recent.source==source && pos>=recent.pos && (uint64_t)(pos-recent.pos)+n<=recent.n) {
            if(memcmp(recent.data+(pos-recent.pos),(void*)XBOX_PTR(buf),n))
                return complete_io(io,0xc000003e,0,8);
        } else for(unsigned k=0;k<n;) {
            unsigned take=n-k>TEMP_SIZE?TEMP_SIZE:n-k;
            if (!read_asset(source,pos+k,scratch[id].data,take) ||
                memcmp(scratch[id].data,(void*)XBOX_PTR(buf+k),take))
                return complete_io(io,0xc000003e,0,8);
            k+=take;
        }
        f->pos=pos+n;
        if (scratch[id].size<f->pos) scratch[id].size=f->pos;
        return complete_io(io,0,n,8);
    }
    if ((uint64_t)pos+n>capacity(id) || (uint64_t)buf+n>0x4000000)
        return complete_io(io,0xc000007f,0,8);
    if (pos>scratch[id].size)
        memset(contents(id)+scratch[id].size,0,pos-scratch[id].size);
    memcpy(contents(id)+pos,(void*)XBOX_PTR(buf),n);
    f->pos=pos+n;
    if (scratch[id].size<f->pos) scratch[id].size=f->pos;
    complete_io(io,0,n,8);
}
static void nt_flush(void) {
    complete_io(arg(1),file_for(arg(0))?0:0xc0000008,0,2);
}
static void nt_set_information(void) {
    File *f=file_for(arg(0));
    if (!f) return complete_io(arg(1),0xc0000008,0,5);
    if (arg(4)==14 && arg(3)>=8) f->pos=MEM32(arg(2));
    else if ((arg(4)==19 || arg(4)==20) && arg(3)>=8 && f->index>=TEMP_BASE+6) {
        unsigned id=f->index-TEMP_BASE,ptr=arg(2),size=MEM32(ptr);
        if (MEM32(ptr+4) || size>capacity(id) || cached_asset(id)>=0)
            return complete_io(arg(1),0xc000007f,0,5);
        unsigned old=scratch[id].size;
        if (arg(4)==19 && size>=old) return complete_io(arg(1),0,0,5);
        if (old<size) memset(contents(id)+old,0,size-old);
        scratch[id].size=size;
    }
    else if (arg(4)!=4) {fprintf(stderr,"File set %u\n",arg(4));return complete_io(arg(1),0xc0000003,0,5);}
    complete_io(arg(1),0,0,5);
}
static void system_time(void) {
    uint64_t t=127750176000000000ull+elapsed;
    uint32_t p=arg(0);
    MEM32(p)=t;
    MEM32(p+4)=t>>32;
    finish(0,1);
}


static void disk_control(void) {
    File *f=file_for(arg(0));
    unsigned io=arg(4),cmd=arg(5),out=arg(8),len=arg(9);
    if (!f || f->index<TEMP_BASE || f->index>=TEMP_BASE+6) halt_at("Device request",cmd);
    unsigned part=f->index-TEMP_BASE;
    if (cmd==0x70000 && len>=24) {
        MEM32(out)=16383;
        MEM32(out+4)=0;
        MEM32(out+8)=11;
        MEM32(out+12)=16;
        MEM32(out+16)=63;
        MEM32(out+20)=512;
        return complete_io(io,0,24,10);
    }
    if (cmd==0x74004 && len>=32) {
        uint32_t sectors=part==1?0x465400:part==2?0xfa000:0x177000;
        for (unsigned i=0;i<32;i+=4) MEM32(out+i)=0;
        MEM32(out+8)=sectors*512;
        MEM32(out+20)=part;
        return complete_io(io,0,32,10);
    }
    halt_at("Disk request",cmd);
}

static void fs_control(void) {
    // Match xboxrecomp's unsupported reply for volume dismount.
    complete_io(arg(4),0xc00000bb,0,10);
}

#include <fnmatch.h>
#include "game_manifest.h"
static void query_directory(void) {
    File *dir=file_for(arg(0));
    unsigned io=arg(4),out=arg(5),cap=arg(6);
    if (dir && dir->index==-6) return complete_io(io,0x80000006,0,10);
    if (dir && (dir->index==-8 || dir->index==-9 || dir->index<=-100) && arg(7)==1) {
        char prefix[514],pat[256]="*";
        if(dir->index<=-100) snprintf(prefix,sizeof prefix,"%s/",scratch[-100-dir->index].name);
        else strcpy(prefix,dir->index==-8?"U:/":"T:/");
        if(arg(9)) dir->pos=0;
        if(arg(8) && !read_string(arg(8),pat,sizeof pat)) return complete_io(io,0xc000000d,0,10);
        size_t len=strlen(prefix);
        for(;dir->pos<SAVE_COUNT;dir->pos++) {
            int i=SAVE_FIRST+dir->pos;
            if(strncasecmp(scratch[i].name,prefix,len)) continue;
            const char *name=scratch[i].name+len;
            if(strchr(name,'/') || (*pat && strcmp(pat,"*.*") && fnmatch(pat,name,FNM_CASEFOLD))) continue;
            unsigned n=strlen(name);
            if(cap<64+n || (uint64_t)out+64+n>0x4000000) return complete_io(io,0x80000005,0,10);
            memset((void*)XBOX_PTR(out),0,64+n);
            MEM32(out+4)=dir->pos++;
            MEM32(out+40)=scratch[i].size;
            MEM32(out+48)=(scratch[i].size+16383)&~16383u;
            MEM32(out+56)=folder[i]?16:128;
            MEM32(out+60)=n;
            memcpy((void*)XBOX_PTR(out+64),name,n);
            return complete_io(io,0,64+n,10);
        }
        return complete_io(io,0x80000006,0,10);
    }
    if (!dir || dir->index>-2 || (dir->index<-5 && dir->index!=-7) || arg(7)!=1) return complete_io(io,0xc000000d,0,10);
    if (arg(9)) dir->pos=0;
    char pattern[256]="*";
    if (arg(8) && !read_string(arg(8),pattern,sizeof pattern)) return complete_io(io,0xc000000d,0,10);
    for (;dir->pos<NGB_MANIFEST_COUNT;dir->pos++) {
        const NgbManifestFile *f=&s_game_manifest[dir->pos];
        const char *prefix=dir->index==-7?"":folders[-2-dir->index];
        if (dir->index==-7) {
            int found=0;
            for (int j=6;j<256;j++) if (scratch[j].name[0] && scratch[j].size==f->size &&
                !strncasecmp(scratch[j].name,"Z:/",3) && !strcasecmp(scratch[j].name+3,f->path)) {
                found=1; break;
            }
            if (!found) continue;
        }
        if (strncasecmp(f->path,prefix,strlen(prefix))) continue;
        const char *name=f->path+strlen(prefix);
        if (strchr(name,'/') || fnmatch(pattern,name,FNM_CASEFOLD)) continue;
        unsigned n=strlen(name);
        if (cap<64+n) return complete_io(io,0x80000005,0,10);
        memset((void*)XBOX_PTR(out),0,64+n);
        MEM32(out+4)=dir->pos++;
        MEM32(out+40)=f->size;
        MEM32(out+48)=(f->size+2047)&~2047u;
        MEM32(out+56)=1;
        MEM32(out+60)=n;
        memcpy((void*)XBOX_PTR(out+64),name,n);
        return complete_io(io,0,64+n,10);
    }
    complete_io(io,0x80000006,0,10);
}












