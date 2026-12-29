// SPDX-License-Identifier: GPL-3.0-or-later
extern void ngb_ctx_switch(void **save,void *load);
enum { LIMIT=128, BASE=0xbeef0001u };
typedef struct {
    void *sp; uint8_t *host; unsigned closed;
    RecompRegs regs;
    unsigned object,level,suspended,done,waiting,priority,boost;
    uint64_t wake;
} Task;
static Task tasks[LIMIT];
static unsigned active,count;
static struct {unsigned valid,signaled,automatic;} events[128];
static int ready(unsigned h) {
    if (h-BASE<count) return tasks[h-BASE].done;
    if (h-0x6000<128 && events[h-0x6000].valid) return events[h-0x6000].signaled;
    return -1;
}
static void schedule(void) {
    unsigned old=active;
    uint64_t next=UINT64_MAX;
    for (;;) {
        for (unsigned i=1;i<=count;i++) {
            unsigned id=(old+i)%count;
            Task *t=tasks+id;
            if (t->done || t->suspended) continue;
            if (t->wake>elapsed && (!t->waiting || !ready(t->waiting))) {
                if (t->wake<next) next=t->wake;
                continue;
            }
            if (id==old) return;
            tasks[old].regs=g_regs;
            tasks[old].level=irql;
            active=id;
            g_regs=t->regs;
            irql=t->level;
            ngb_ctx_switch(&tasks[old].sp,t->sp);
            return;
        }
        if (next==UINT64_MAX) halt_at("Deadlock",tasks[old].waiting);
        elapsed=next;
    }
}
static void terminate_task(void) {
    unsigned obj=tasks[active].object;
    MEM32(obj+0x120)=arg(0);
    MEM32(obj+4)=1;
    fprintf(stderr,"Exit thread %u status %08x\n",active,arg(0));
    tasks[active].done=1;
    schedule();
    halt_at("Thread exit",active);
}
static void worker(void) {
    recomp_lookup(0x3298ad)();
    terminate_task();
}
static void start_thread(void) {
    // Reclaim completed stacks even if XAPI still holds a handle to query
    // the object's exit status. The object itself stays until handle close.
    for(unsigned i=1;i<count;i++) if(tasks[i].done && tasks[i].host && i!=active) {
        unsigned base=tasks[i].object/PAGE-1;
        for(unsigned j=base+2;j<PAGES && owner[j]==base;j++)
            owner[j]=protection[j]=persistent[j]=committed[j]=0;
        free(tasks[i].host);
        tasks[i].host=NULL;
    }
    unsigned slot=count;
    for(unsigned i=1;i<count;i++) if(tasks[i].closed && tasks[i].done && i!=active) {
        Task *old=tasks+i;
        unsigned base=old->object/PAGE-1;
        for(unsigned j=base;j<PAGES && owner[j]==base;j++)
            owner[j]=protection[j]=persistent[j]=committed[j]=0;
        free(old->host);
        *old=(Task){0};
        slot=i;
        break;
    }
    if (arg(9)!=0x3298ad || slot>=LIMIT) halt_at("Thread entry",arg(9));
    unsigned id=slot,a=arg(5),b=arg(6); if (id==count) count++;
    Task *t=tasks+id;
    if (arg(0)) MEM32(arg(0))=BASE+id;
    if (arg(4)) MEM32(arg(4))=id+1;
    if (!id) {
        t->object=0x760000;
        g_esp-=12;
        MEM32(g_esp)=0; MEM32(g_esp+4)=a; MEM32(g_esp+8)=b;
        worker();
        return;
    }
    unsigned size=arg(2)<16384?16384:arg(2);
    if (size>0x400000 || arg(3)>PAGE) halt_at("Thread stack",size);
    unsigned fs=allocate_pages(size+3*PAGE,0,UINT32_MAX,PAGE,4);
    uint8_t *host=calloc(1,2097152);
    if (!fs || !host) halt_at("No thread memory",id);
    for (unsigned i=0;i<2097152;i+=4096) ((volatile uint8_t*)host)[i]=0;
    uint64_t *sp=(uint64_t*)(host+2097152)-9;
    sp[0]=0x037f00001f80ull;
    sp[7]=(uintptr_t)worker;
    t->sp=sp; t->host=host;
    t->suspended=!!arg(7);
    t->object=fs+PAGE;
    unsigned tls=fs+2*PAGE,stack=fs+3*PAGE+size-12;
    MEM32(fs)=UINT32_MAX; MEM32(fs+4)=tls+arg(3);
    MEM32(fs+8)=fs+3*PAGE; MEM32(fs+24)=fs;
    MEM32(fs+32)=t->object+512; MEM32(fs+40)=t->object;
    MEM32(t->object+40)=tls;
    MEM32(stack)=0; MEM32(stack+4)=a; MEM32(stack+8)=b;
    t->regs=(RecompRegs){.r_fs_base=fs,.r_esp=stack,.r_fp_control_word=0x37f,.r_fp_cc=0x4000};
    fprintf(stderr,"Thread %u start %08x fs %08x\n",id,a,fs);
    finish(0,10);
}
static void adjust_suspend(int add) {
    unsigned i=arg(0)==0xfffffffeu?active:arg(0)-BASE;
    if (i>=count) return finish(0xc0000008,2);
    unsigned *v=&tasks[i].suspended;
    if (arg(1)) MEM32(arg(1))=*v;
    if (add || *v) *v+=add?1:-1;
    finish(0,2);
    if ((i==active && *v) || (!add && !*v)) schedule();
}
static void resume_task(void){adjust_suspend(0);}
static void suspend_task(void){adjust_suspend(1);}
static void yield_task(void){finish(0,0);schedule();}
static void reference_task(void){
    unsigned i=arg(0)==0xfffffffeu?active:arg(0)-BASE;
    if (i>=count) return finish(0xc0000008,3);
    MEM32(arg(2))=tasks[i].object;
    finish(0,3);
}
static void dereference_task(void){finish(0,0);}
static Task *current_object(void){
    for(unsigned i=0;i<count;i++) if(tasks[i].object==arg(0)) return tasks+i;
    halt_at("Thread object",arg(0));
}
static void get_priority(void){finish(current_object()->priority,1);}
static void set_priority(void){Task *t=current_object();unsigned old=t->priority;t->priority=arg(1);finish(old,2);}
static void set_boost(void){Task *t=current_object();unsigned old=t->boost;t->boost=arg(1);finish(old,2);}
static void new_event(void){
    for(unsigned i=0;i<128;i++) if(!events[i].valid){
        events[i].valid=1; events[i].automatic=!!arg(2); events[i].signaled=!!arg(3);
        MEM32(arg(0))=0x6000+i;
        return finish(0,4);
    }
    finish(0xc000009a,4);
}
static void signal_event(void){
    unsigned i=arg(0)-0x6000;
    if(i>=128 || !events[i].valid) return finish(0xc0000008,2);
    if(arg(1)) MEM32(arg(1))=events[i].signaled;
    events[i].signaled=1;
    finish(0,2);
}
static void wait_for(unsigned n){
    unsigned h=arg(0),p=arg(n-1);
    if(ready(h)<0) halt_at("Wait handle",h);
    Task *t=tasks+active;
    int64_t dt=p?(int64_t)(MEM32(p)|((uint64_t)MEM32(p+4)<<32)):0;
    t->wake=!p?UINT64_MAX:dt<0?elapsed-(uint64_t)dt:(uint64_t)dt;
    t->waiting=h;
    while(!ready(h) && elapsed<t->wake) schedule();
    t->waiting=t->wake=0;
    unsigned ok=ready(h);
    if(h-0x6000<128 && events[h-0x6000].automatic) events[h-0x6000].signaled=0;
    finish(ok?0:0x102,n);
}
static void wait_short(void){wait_for(3);}
static void wait_ex(void){wait_for(4);}





