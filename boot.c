// SPDX-License-Identifier: GPL-3.0-or-later
// Stop at an unsupported call instead of
// synthesizing a successful return or allowing the caller to continue.
#include <stdio.h>
#include <stdlib.h>
#include "recomp_funcs.h"

RECOMP_TLS RecompRegs g_regs;
ptrdiff_t g_xbox_mem_offset;
int g_force_return;
uint32_t g_xbox_code_lo=0x11000, g_xbox_code_hi=0x3e1420;
uint32_t g_recomp_capture_va=1;
volatile uint32_t g_icall_trace[ICALL_TRACE_SIZE], g_icall_trace_idx;
volatile uint64_t g_icall_count, g_icall_guard_hits, g_icall_guard_misses;
static jmp_buf exit_point;
static uint32_t last, calls, frame_id;
static char result[128];

_Noreturn void halt_at(const char *reason, uint32_t id) {
    snprintf(result,sizeof result,"%s %08X  /  last %08X  /  calls %u",reason,id,last,calls);
    longjmp(exit_point,1);
}

// OHCI bring-up with two empty root ports per controller. The translated
// loads/stores use lvalues, so settle command bits on the next access.
static uint32_t usb_regs[2][1028], usb_cycles[2];
static uintptr_t usb_address(uint32_t va) {
    unsigned bus=(va>>15)&1, offset=va&4095;
    uint32_t *reg=usb_regs[bus];
    if (!usb_cycles[bus]++) {
        reg[0x34/4]=0x27782edf;
        reg[0x48/4]=0x202;
    }
    reg[0]=0x10;
    if (reg[2]&1) {
        reg[1]&=~0xc0u;
        reg[2]=reg[3]=reg[4]=0;
    }
    reg[3]=0;
    reg[4]&=~reg[5];
    reg[5]=0;
    reg[0x38/4]=(usb_cycles[bus]*977)&0x3fff;
    reg[0x3c/4]=(usb_cycles[bus]>>3)&0xffff;
    reg[0x54/4]=reg[0x58/4]=0x100;
    return (uintptr_t)reg+offset;
}
static _Alignas(16) uint8_t gpu_aperture[0x1000000+16],kernel_page[4096+16];
#define RETIRED 0x10000000u
static _Alignas(16) uint8_t retired[512][4096];
uintptr_t ngb_address(uint32_t va) {
    if(va-RETIRED<sizeof retired)return (uintptr_t)retired+(va-RETIRED);
    if (va-0x80010000u<4096) return (uintptr_t)kernel_page+(va-0x80010000u);
    // Linear and tiled apertures address the same physical RAM.
    if (va-0x80000000u<0x04000000u || va-0xf0000000u<0x04000000u)
        va&=0x03ffffff;
    if (va<0x04000000) return (uintptr_t)g_xbox_mem_offset+va;
    if ((va&0xffff7000u)==0xfed00000u) return usb_address(va);
    if (va-0xfd000000u<0x1000000u) {
        unsigned off=va-0xfd000000;
        uint32_t *r=(uint32_t*)(gpu_aperture+(off&~3u));
        switch (off&~3u) {
            case 0x100410:*r&=~0x10000u;break;
            case 0x100:case 0x1100:case 0x2100:case 0x400100:case 0x600100:*r=0;break;
            case 0x2400:case 0x3214:*r|=16;break;
            case 0x800044:*r=r[-1];break;
        }
        return (uintptr_t)gpu_aperture+off;
    }
    halt_at("Unmapped",va);
}

static void advance_timers(void), quantum(void);
int recomp_capture_entry(uint32_t va) {
    advance_timers();
    if (va==0x30da60) {extern void poll_pad(void);poll_pad();}
    uint32_t dev=MEM32(0x3d83c8);
    if (dev==0x3d5f20) {
        uint32_t fence=MEM32(dev+0x30);
        if (fence>=0x10000 && (fence&0x3ffffff)<0x3fffffc &&
            (fence<0x4000000 || fence-0x80000000u<0x4000000))
            MEM32(fence)=MEM32(dev+0x2c);
    }
    if (calls>=3999990) fprintf(stderr,"Call %08x from %08x esp=%08x\n",va,MEM32(g_esp),g_esp);
    // Keep a request to advance the chapter card while assets finish loading.
    static unsigned pending;
    if (va==0x30de40) {
        unsigned player=MEM8(0xdb932e);
        if (player<4 && MEM8(0xdb9894)==1 && MEM32(0x8db028)==3 && MEM32(0x8daf24)) {
            unsigned pad=0xd219a8+player*0x78;
            if (MEM32(pad)&0x510) pending=1;
            if (pending && !MEM8(0xd52f2d)) {
                MEM32(pad)|=0x100;
                if (!(frame_id%30)) fprintf(stderr,"Chapter confirm %u\n",frame_id);
            }
        } else pending=0;
    }
    if (va==0x2fe1d0 && !(frame_id%60)) fprintf(stderr,"Stage task %08x input %x\n",MEM32(g_esp),MEM32(0xd219a8));
    // CRI may poll between submission and transition to reading. If the
    // matching child has already delivered every sector to this destination,
    // resume the parent via its original completion path (sub_00330930).
    if (va==0x330930) {
        uint32_t req=MEM32(g_esp+4);
        if (req>=0xc26e60 && req<0xc27ee8 && MEM8(req+1)==1 && !MEM8(req+3)) {
            uint32_t child=MEM32(req+4),stream=MEM32(req+8),n=MEM32(req+0x1c);
            if (child && stream && n && n<=32768 &&
                MEM8(child+1)==3 && MEM32(child+4)==stream &&
                MEM32(child+0x58)==MEM32(req+0x14)+n &&
                MEM32(stream+0x1c)==MEM32(req+0x24) &&
                MEM32(stream+0x28)==n*2048 && MEM32(req+0x28)==n*2048) {
                fprintf(stderr,"CRI completed read %08x sectors %u\n",req,n);
                MEM8(req+1)=2;
            }
        }
    }
    last=va;
    ++calls;
    // Do not preempt XDK/CRI while a request is being published. Kernel
    // waits and the frame boundary still yield to the streaming workers.
    if (!(calls%1024) && (!MEM32(0x45f5d4) || frame_id<2)) quantum();
    if (calls>4000000) halt_at("Budget",va);
    return 0;
}
void recomp_spin_pause(uint32_t va) {halt_at("Spin",va);}
void recomp_unimpl(const char *s,uint32_t va) {
    // No non-coherent guest CPU cache. Order stores before GPU kick-off.
    if (!strcmp(s,"wbinvd")) {__atomic_thread_fence(__ATOMIC_SEQ_CST);return;}
    fprintf(stderr,"Unknown instruction %s at %08x\n",s,va);
    halt_at("Instruction",va);
}
void recomp_icall_fail_log(uint32_t va) {halt_at("Indirect",va);}
// The generated ICALL macro drops non-code targets and repairs ESP.
void recomp_icall_not_code_log(uint32_t va) {
    static unsigned rejected;
    if (++rejected>16) halt_at("Repeated invalid call",va);
    fprintf(stderr,"Rejected data address %08x after %08x\n",va,last);
}
void recomp_debug_service(uint32_t svc,uint32_t arg) {halt_at("Debug",svc);}
uint32_t xbox_PortIn(uint32_t p,int n) {
    static unsigned field;
    if ((p&65535)==0x80c0) return (++field&1)<<5;
    if ((p&65535)==0x8008) return (xbox_ReadTimeStampCounter()*3579545ull/733333333ull)&0xffffff;
    return 0;
}
void xbox_PortOut(uint32_t p,uint32_t v,int n) { /* No GPIO output attached. */ }
recomp_func_t recomp_lookup_manual(uint32_t va) {return NULL;}
#include "exports.h"
#define IMPORTS 145
#define THUNKS 0xfe000000u
static uint32_t ordinal[IMPORTS];
static void critical_section(void) {
    g_eax=0;
    g_esp+=8;
}
static uint32_t arg(unsigned i) {return MEM32(g_esp+4+4*i);}
static void finish(uint32_t value,unsigned count) {
    g_eax=value;
    g_esp+=4+4*count;
}
#include "integrity.h"
static void *buffer_arg(unsigned i,unsigned len){
    uint32_t p=arg(i);
    if((uint64_t)p+len>0x4000000)halt_at("Buffer",p);
    return p?(void*)XBOX_PTR(p):NULL;
}
static void sha_init(void){xbox_XcSHAInit(buffer_arg(0,92));finish(0,1);}
static void sha_update(void){xbox_XcSHAUpdate(buffer_arg(0,92),buffer_arg(1,arg(2)),arg(2));finish(0,3);}
static void sha_final(void){xbox_XcSHAFinal(buffer_arg(0,92),buffer_arg(1,20));finish(0,2);}
static void digest(void){xbox_XcHMAC(buffer_arg(0,arg(1)),arg(1),buffer_arg(2,arg(3)),arg(3),buffer_arg(4,arg(5)),arg(5),buffer_arg(6,20));finish(0,7);}
#include "vm.h"
static void stack_create(void){
    unsigned size=arg(0),base=allocate_pages(size,0,UINT32_MAX,PAGE,4);
    finish(base?base+size:0,2);
}
static void stack_delete(void){
    g_esp+=4;
    release_pages();
}
static void memory_stats(void){
    unsigned p=arg(0),available=0;
    if(!p || MEM32(p)!=36) return finish(0xc0000004,1);
    for(unsigned i=FIRST;i<PAGES;i++) if(!owner[i]) available++;
    memset((void*)XBOX_PTR(p+4),0,32);
    MEM32(p+4)=PAGES;
    MEM32(p+8)=available;
    MEM32(p+12)=MEM32(p+16)=(PAGES-available)*PAGE;
    finish(0,1);
}
static uint32_t av_mode,saved_display,framebuffer,pitch;
static void av_get(void) {finish(saved_display,0);}
static void av_set(void) {saved_display=arg(0);finish(0,1);}
static void av_encoder(void) {
    uint32_t option=arg(1),out=arg(3),value=0;
    switch (option) {
        case 1: value=av_mode;break;
        case 2: av_mode=arg(2);break;
        case 6: value=0x00480104;break;
        case 8: value=4;break;
        case 9: case 14: value=0x57;break;
    }
    if (out) MEM32(out)=value;
    finish(0,4);
}
static void display_mode(void) {
    av_mode=arg(2);
    pitch=arg(4);
    framebuffer=arg(5);
    fprintf(stderr,"Display mode %08x pitch %u base %08x\n",av_mode,pitch,framebuffer);
    finish(0,6);
}
static void gpu_claim(void) {
    unsigned n=arg(0);
    if (n==UINT32_MAX) n=128*1024;
    if (arg(1)) MEM32(arg(1))=0;
    if (n>128*1024) halt_at("GPU instance size",n);
    finish(0x84000000-n,2);
}
#include "timer.h"
#include "threads.h"
static void quantum(void) { if (count && !irql) schedule(); }
void new_frame(void) {
    static uint64_t previous;
    if (elapsed<previous+166667) elapsed=previous+166667;
    previous=elapsed;frame_id++;
    calls=0;
    quantum();
}
static void delay_thread(void) {
    unsigned p=arg(2);
    if (!p) halt_at("Infinite wait",last);
    uint64_t due=MEM32(p)|((uint64_t)MEM32(p+4)<<32);
    tasks[active].wake=(int64_t)due<0?elapsed-due:due; schedule(); tasks[active].wake=0;
    finish(0,3);
}
static void stall_cpu(void) { elapsed+=10ull*arg(0); finish(0,1); }
#include "status.h"
#include <strings.h>
static struct {char name[128],target[256];} links[16];
static int read_string(uint32_t desc,char *out,unsigned size) {
    if (!desc) return 0;
    unsigned len=MEM16(desc),buf=MEM32(desc+4);
    if (!buf || !len || len>=size || (uint64_t)buf+len>0x4000000) return 0;
    memcpy(out,(void*)XBOX_PTR(buf),len);
    out[len]=0;
    return 1;
}
#include "files.h"
extern int section_ref(uint32_t address,int load);
static void load_section(void) {finish(section_ref(arg(0),1)?0:0xc000000d,1);}
static void unload_section(void) {finish(section_ref(arg(0),0)?0:0xc000000d,1);}
static void equal_string(void) {
    uint32_t a=arg(0),b=arg(1),fold=arg(2),n=MEM16(a);
    if (n!=MEM16(b)) return finish(0,3);
    uint32_t x=MEM32(a+4),y=MEM32(b+4);
    for (unsigned i=0;i<n;i++) {
        unsigned left=MEM8(x+i),right=MEM8(y+i);
        if (fold && left>='A' && left<='Z') left+=32;
        if (fold && right>='A' && right<='Z') right+=32;
        if (left!=right) return finish(0,3);
    }
    finish(1,3);
}
static void open_link(void) {
    char name[128];
    uint32_t out=arg(0),obj=arg(1);
    if (!out || !obj || !read_string(MEM32(obj+4),name,sizeof name))
        return finish(0xc000000d,2);
    for (unsigned i=0;i<16;i++) if (!strcasecmp(links[i].name,name)) {
        MEM32(out)=0x5000+i;
        return finish(0,2);
    }
    finish(0xc0000034,2);
}
static void query_link(void) {
    unsigned i=arg(0)-0x5000,out=arg(1),len=arg(2);
    if (i>=16 || !links[i].name[0]) return finish(0xc0000008,3);
    unsigned n=strlen(links[i].target),ptr=MEM32(out+4);
    if (len) MEM32(len)=n;
    if (n>MEM16(out+2) || (uint64_t)ptr+n>0x4000000) return finish(0xc0000023,3);
    memcpy((void*)XBOX_PTR(ptr),links[i].target,n);
    MEM16(out)=n;
    finish(0,3);
}
static void create_link(void) {
    char name[128],target[256];
    if (!read_string(arg(0),name,sizeof name) || !read_string(arg(1),target,sizeof target))
        return finish(0xc000000d,2);
    int empty=-1;
    for (int i=0;i<16;i++) {
        if (!strcasecmp(links[i].name,name)) return finish(0xc0000035,2);
        if (!links[i].name[0]) empty=i;
    }
    if (empty<0) return finish(0xc0000017,2);
    strcpy(links[empty].name,name);
    strcpy(links[empty].target,target);
    finish(0,2);
}
static void delete_link(void) {
    char name[128];
    if (!read_string(arg(0),name,sizeof name)) return finish(0xc000000d,1);
    for (int i=0;i<16;i++) if (!strcasecmp(links[i].name,name)) {
        links[i].name[0]=0;
        return finish(0,1);
    }
    finish(0xc0000034,1);
}
static void frequency(void) {
    g_edx=0;
    finish(3375000,0);
}
static void counter(void) {
    static uint64_t tick;
    tick+=3375;
    g_edx=tick>>32;
    finish((uint32_t)tick,0);
}
static void query_setting(void) {
    uint32_t key=arg(0), type=arg(1), dest=arg(2), n=arg(3), len=arg(4);
    if (!dest || n>4096 || (uint64_t)dest+n>0x4000000) return finish(0xc000000d,5);
    uint32_t value=0;
    switch (key) {
        case 0: value=(uint32_t)-300; break;
        case 7: case 0x12: case 0x103: value=1; break;
        case 8: value=0x80000; break;
        case 0x104: value=0x00400100; break;
    }
    if (type) MEM32(type)=4;
    if (key==0xff || key==0xffff) {
        memset((void*)XBOX_PTR(dest),0,n);
        if (len) MEM32(len)=n;
    } else {
        if (len) MEM32(len)=4;
        if (n<4) return finish(0xc0000023,5);
        MEM32(dest)=value;
    }
    finish(0,5);
}
static void ansi_string(void) {
    uint32_t out=arg(0),ptr=arg(1),n=0;
    if (ptr) while (n<65534 && MEM8(ptr+n)) n++;
    MEM16(out)=n;
    MEM16(out+2)=ptr?n+1:0;
    MEM32(out+4)=ptr;
    finish(0,2);
}
static void compare_ulong(void) {
    uint32_t ptr=arg(0),n=arg(1)&~3u,value=arg(2),i=0;
    while (i<n && MEM32(ptr+i)==value) i+=4;
    finish(i,3);
}
static void create_device(void) {
    unsigned ext=arg(1),out=arg(5);
    if (!out || ext>0x100000) return finish(0xc000000d,6);
    unsigned obj=allocate_pages(0x38+ext,0,UINT32_MAX,PAGE,4);
    if (!obj) return finish(0xc000009a,6);
    MEM16(obj+2)=0x38;
    MEM32(obj+4)=1;
    MEM32(obj+8)=arg(0);
    MEM32(obj+24)=ext?obj+0x38:0;
    MEM8(obj+28)=arg(3);
    MEM8(obj+29)=1;
    MEM32(out)=obj;
    finish(0,6);
}
// Guest RAM is resident throughout the session. No host page locking needed.
static void pin_buffer(void) {finish(0,3);}
static void pin_page(void) {finish(0,2);}
static void pci_config(void) {
    if (!arg(5) && arg(3) && (uint64_t)arg(3)+arg(4)<=0x4000000)
        memset((void*)XBOX_PTR(arg(3)),0,arg(4));
    finish(0,6);
}
static void init_interrupt(void) {
    uint32_t p=arg(0);
    if (!p || p>0x4000000-44) halt_at("Interrupt object",p);
    memset((void*)XBOX_PTR(p),0,44);
    for (int i=0;i<3;i++) MEM32(p+4*i)=arg(i+1);
    finish(0,7);
}
static uint32_t interrupts[256];
static void connect_interrupt(void) {
    unsigned p=arg(0),vector=MEM32(p+8);
    if (vector>=256 || interrupts[vector]) return finish(0,1);
    interrupts[vector]=p;
    finish(1,1);
}
static void disconnect_interrupt(void) {
    unsigned p=arg(0),vector=MEM32(p+8);
    if (vector>=256 || interrupts[vector]!=p) return finish(0,1);
    interrupts[vector]=0;
    finish(1,1);
}
static void vector_for_interrupt(void) {
    if (arg(1)) MEM8(arg(1))=arg(0);
    finish(arg(0),2);
}
static void wait_object(void) {
    unsigned p=arg(0);
    if (p==0x3d5f20+0x1dbc) {
        elapsed+=166667;
        MEM32(p+4)=1;
    }
    if (!MEM32(p+4)) halt_at("Wait object",p);
    if (MEM8(p)==1) MEM32(p+4)=0;
    finish(0,5);
}
static void set_event(void) {
    unsigned p=arg(0),old=MEM32(p+4);
    MEM32(p+4)=1;
    finish(old,3);
}
static void register_shutdown(void) {
    // No shutdown callbacks are run during the boot probe.
    finish(0,2);
}
static void initialize_timer(void) {
    uint32_t p=arg(0);
    MEM8(p)=8+(arg(1)&1);
    MEM8(p+2)=10;
    MEM32(p+4)=0;
    MEM32(p+8)=MEM32(p+12)=p+8;
    finish(0,2);
}
static void initialize_dpc(void) {
    uint32_t p=arg(0);
    MEM16(p)=19;
    MEM32(p+12)=arg(1);
    MEM32(p+16)=arg(2);
    finish(0,3);
}
static void initialize_lock(void) {
    uint32_t p=arg(0);
    MEM32(p+16)=UINT32_MAX;
    MEM32(p+20)=MEM32(p+24)=0;
    finish(0,1);
}
recomp_func_t recomp_lookup_kernel(uint32_t va) {
    uint32_t off=va-THUNKS;
    if (off>=IMPORTS*4 || (off&3)) return NULL;
    if (calls<8000 && elapsed<2000000 && ordinal[off/4]!=277 && ordinal[off/4]!=294) fprintf(stderr,"[%08x] kernel %u at esp=%08x\n",last,ordinal[off/4],g_esp);
    switch (ordinal[off/4]) {
        case 189: return new_event;
        case 225: return signal_event;
        case 233: return wait_short;
        case 234: return wait_ex;
        case 224: return resume_task;
        case 231: return suspend_task;
        case 238: return yield_task;
        case 258: return terminate_task;
        case 246: return reference_task;
        case 250: return dereference_task;
        case 143: return set_priority;
        case 144: return set_boost;
        case 124: return get_priority;
        case 207: return query_directory; case 169: return stack_create; case 170: return stack_delete; case 181: return memory_stats; case 335:return sha_init; case 336:return sha_update; case 337:return sha_final; case 340:return digest; case 128: return system_time;
        case 226: return nt_set_information;
        case 236: return nt_write;
        case 196: return disk_control;
        case 200: return fs_control;
        case 198: return nt_flush;
        case 187: return nt_close;
        case 190: return nt_create;
        case 195: return nt_delete;
        case 202: return nt_open;
        case 211: return nt_information;
        case 218: return nt_volume;
        case 219: return nt_read;
        case 97: return cancel_timer;
        case 129: return raise_dpc;
        case 149: return set_timer;
        case 150: return set_timer_ex;
        case 160: case 161: return change_level;
        case 1: return av_get;
        case 2: return av_encoder;
        case 3: return display_mode;
        case 4: return av_set;
        case 168: return gpu_claim;
        case 159: return wait_object;
        case 145: return set_event;
        case 46: return pci_config;
        case 99: return delay_thread;
        case 151: return stall_cpu;
        case 98: return connect_interrupt;
        case 100: return disconnect_interrupt;
        case 109: return init_interrupt;
        case 175: return pin_buffer;
        case 176: return pin_page;
        case 44: return vector_for_interrupt;
        case 65: return create_device;
        case 67: return create_link;
        case 69: return delete_link;
        case 126: return counter;
        case 127: return frequency;
        case 301: return bridge_RtlNtStatusToDosError;
        case 24: return query_setting;
        case 203: return open_link;
        case 215: return query_link;
        case 279: return equal_string;
        case 327: return load_section;
        case 328: return unload_section;
        case 269: return compare_ulong;
        case 289: return ansi_string;
        case 47: return register_shutdown;
        case 107: return initialize_dpc;
        case 113: return initialize_timer;
        case 15: return alloc_pool;
        case 17: case 171: return release_pages;
        case 23: case 180: return allocation_size;
        case 165: return alloc_contiguous;
        case 166: return alloc_extended;
        case 173: return physical_address;
        case 178: return persist_pages;
        case 179: return query_protection;
        case 182: return set_protection;
        case 184: return vm_alloc;
        case 199: return vm_free;
        case 217: return vm_query;
        case 291: return initialize_lock;
        case 255: return start_thread;
        case 277: case 294: return critical_section;
        default: halt_at("Kernel ordinal",ordinal[off/4]);
    }
}
const char *boot(uint8_t *memory) {
    kernel_page[0x3c]=0x80;
    g_xbox_mem_offset=(ptrdiff_t)memory;
    g_regs=(RecompRegs){.r_fs_base=0x4000,.r_fp_control_word=0x037f,.r_fp_cc=0x4000,.r_esp=0xf7fff0};
    MEM32(0x4000)=0xffffffff;
    // XAPI computes a negative TLS index relative to fs:[4]. Keep the
    // template away from the bootstrap stack and its return addresses.
    uint32_t tls=MEM32(0x1012c);
    if (tls<0x10000 || tls>0x4000000-24) return "Bad TLS directory";
    uint32_t start=MEM32(tls),size=MEM32(tls+4)-start,zero=MEM32(tls+16);
    if ((uint64_t)size+zero>0x1f0 || (uint64_t)start+size>0x4000000) return "Bad TLS template";
    uint32_t total=((size+zero+15)&~15u)+4;
    memset(memory+0x770000,0,0x240);
    memcpy(memory+0x770000,memory+start,size);
    MEM32(0x770000)=0x770200;
    MEM32(0x4004)=0x770000+total;
    MEM32(0x4008)=0x780000;
    MEM32(0x4018)=0x4000;
    MEM32(0x4020)=0x761000;
    MEM32(0x4028)=0x760000;
    MEM32(0x760028)=0x700000;
    extern void dsound_hle_set_hrtf_tables(uint32_t,uint32_t);
    dsound_hle_set_hrtf_tables(0x395430,0x383e70);
    kernel_data_init();
    if (!allocate_pages(128*1024,0x3fe0000,0x3ffffff,PAGE,4)) return "GPU memory reservation failed";
    init_partitions();
    MEM32(XBOX_KERNEL_DATA_BASE+KDATA_DISK_CACHE_PARTS)=3;
    const char *image="\\Device\\CdRom0\\default.xbe";
    unsigned desc=XBOX_KERNEL_DATA_BASE+KDATA_XE_IMAGE_FILENAME;
    unsigned buf=XBOX_KERNEL_DATA_BASE+KDATA_XE_IMAGE_BUF;
    strcpy((char*)XBOX_PTR(buf),image);
    MEM16(desc)=strlen(image);
    MEM16(desc+2)=strlen(image)+1;
    MEM32(desc+4)=buf;
    strcpy(links[0].name,"\\??\\D:");
    strcpy(links[0].target,"\\Device\\CdRom0");
    for (unsigned i=0;i<IMPORTS;i++) {
        uint32_t ptr=0x3e1420+4*i;
        ordinal[i]=MEM32(ptr)&0x7fffffff;
        uint32_t data=kernel_data_va_for_ordinal(ordinal[i]);
        MEM32(ptr)=data ? data : THUNKS+4*i;
    }
    if (!setjmp(exit_point)) {
        recomp_func_t entry=recomp_lookup(0x0032b385);
        if (!entry) halt_at("Missing entry",0x0032b385);
        entry();
        halt_at("Returned",g_eax);
    }
    return result;
}
uint64_t xbox_ReadTimeStampCounter(void) {static uint64_t ticks;return ticks+=733;}
int64_t nv2a_present_now_us(void) {return elapsed/10;}

volatile int apu_host_paused;
uint32_t xbox_HeapAlloc(uint32_t size,uint32_t align) {
    return allocate_pages(size,0,UINT32_MAX,align,4);
}

int xbox_guest_set_event(uint32_t handle) {
    unsigned i=handle-0x6000;
    if (i>=128 || !events[i].valid) return 0;
    events[i].signaled=1;
    return 1;
}




void ngb_wait_us(int64_t us){if (us>0) elapsed+=(uint64_t)us*10;}













