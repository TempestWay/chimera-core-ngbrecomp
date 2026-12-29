// SPDX-License-Identifier: GPL-3.0-or-later
// Guest handles address manifest entries only. No Xbox path reaches host fopen.
extern int disc_index(const char *);
extern uint32_t disc_length(int);
extern int read_asset(int,uint32_t,void *,size_t);

#define FILE_BASE 0x4000u
#define FILE_COUNT 128
typedef struct {int used,index; uint32_t pos;} File;
static File descriptors[FILE_COUNT];
static File *file_for(uint32_t handle) {
    unsigned i=handle-FILE_BASE;
    return i<FILE_COUNT && descriptors[i].used?&descriptors[i]:NULL;
}
static void complete_io(uint32_t io,uint32_t code,uint32_t bytes,unsigned count) {
    fprintf(stderr,"IO status=%08x bytes=%u\n",code,bytes);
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
    fprintf(stderr,"Open %s options=%x\n",rel,options);
    int index=disc_index(rel);
    if ((options&1) && (!*rel || !strncasecmp(rel,"Device/Harddisk0/Partition",26) ||
                        (rel[1]==':' && !rel[2]))) index=-2;
    if (index==-1) return complete_io(io,0xc0000034,0,count);
    for (unsigned i=0;i<FILE_COUNT;i++) if (!descriptors[i].used) {
        descriptors[i]=(File){1,index,0};
        MEM32(out)=FILE_BASE+i;
        return complete_io(io,0,1,count);
    }
    complete_io(io,0xc0000017,0,count);
}
static void nt_open(void) {open_file(0);}
static void nt_create(void) {open_file(1);}
static void nt_close(void) {
    if (arg(0)-0x5000u<16) return finish(0,1);
    File *f=file_for(arg(0));
    if (!f) return finish(0xc0000008,1);
    f->used=0;
    finish(0,1);
}
static void nt_read(void) {
    File *f=file_for(arg(0));
    uint32_t io=arg(4),buf=arg(5),n=arg(6),offset=arg(7);
    if (!f || f->index<0) return complete_io(io,0xc0000008,0,8);
    if (arg(1)||arg(2)) halt_at("Async read",arg(0));
    uint32_t pos=offset?MEM32(offset):f->pos;
    if (pos==0xfffffffe) pos=f->pos;
    unsigned length=disc_length(f->index);
    if (pos>=length) return complete_io(io,0xc0000011,0,8);
    if (n>length-pos) n=length-pos;
    if ((uint64_t)buf+n>0x4000000 || !read_asset(f->index,pos,(void*)XBOX_PTR(buf),n))
        return complete_io(io,0xc000000d,0,8);
    f->pos=pos+n;
    complete_io(io,0,n,8);
}
static void nt_volume(void) {
    File *f=file_for(arg(0));
    uint32_t io=arg(1),p=arg(2);
    if (!f) return complete_io(io,0xc0000008,0,5);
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
    if (arg(4)==14 && arg(3)>=8) {
        MEM32(p)=f->pos;
        MEM32(p+4)=0;
        return complete_io(io,0,8,5);
    }
    if (arg(4)!=5 || arg(3)<24) return complete_io(io,0xc0000003,0,5);
    uint32_t n=f->index<0?0:disc_length(f->index);
    MEM32(p)=(n+2047)&~2047u;
    MEM32(p+4)=MEM32(p+12)=0;
    MEM32(p+8)=n;
    MEM32(p+16)=1;
    MEM32(p+20)=f->index<0?256:0;
    complete_io(io,0,24,5);
}



