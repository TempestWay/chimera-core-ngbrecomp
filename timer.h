// SPDX-License-Identifier: GPL-3.0-or-later
// Time is measured in 100 ns units. Deliver a pending DPC between calls,
// never from a host thread while guest registers are in use.
static uint64_t elapsed;
static uint8_t irql;
static struct timer {uint32_t ptr,dpc,period; uint64_t deadline;} timers[32];

static void arm(int extended) {
    uint32_t ptr=arg(0);
    uint64_t due=arg(1)|((uint64_t)arg(2)<<32);
    struct timer *slot=NULL;
    for (int i=0;i<32;i++) {
        if (timers[i].ptr==ptr) {slot=&timers[i]; break;}
        if (!timers[i].ptr) slot=&timers[i];
    }
    if (!ptr || !slot) halt_at("Timer slots",ptr);
    int armed=slot->ptr!=0;
    slot->ptr=ptr;
    slot->dpc=arg(3+extended);
    slot->period=extended?arg(3):0;
    slot->deadline=(int64_t)due<0?elapsed-due:due;
    MEM32(ptr+4)=0;
    finish(armed,4+extended);
}
static void set_timer(void) {arm(0);}
static void set_timer_ex(void) {arm(1);}
static void cancel_timer(void) {
    for (int i=0;i<32;i++) if (timers[i].ptr==arg(0)) {
        timers[i].ptr=0;
        return finish(1,1);
    }
    finish(0,1);
}
static void raise_dpc(void) {unsigned old=irql;irql=2;finish(old,0);}
static void change_level(void) {unsigned old=irql;irql=g_ecx;finish(old,0);}
static void advance_timers(void) {
    elapsed+=10;
    MEM32(XBOX_KERNEL_DATA_BASE+KDATA_TICK_COUNT)=elapsed/10000;
    if (irql>=2) return;
    for (int i=0;i<32;i++) {
        struct timer *t=&timers[i];
        if (!t->ptr || elapsed<t->deadline) continue;
        uint32_t dpc=t->dpc;
        MEM32(t->ptr+4)=1;
        if (t->period) t->deadline+=10000ull*t->period;
        else t->ptr=0;
        if (!dpc) continue;
        uint32_t va=MEM32(dpc+12);
        recomp_func_t cb=recomp_lookup(va);
        if (!cb) halt_at("Timer callback",va);
        RecompRegs saved=g_regs;
        unsigned old=irql;
        irql=2;
        g_esp-=20;
        MEM32(g_esp)=0;
        MEM32(g_esp+4)=dpc;
        MEM32(g_esp+8)=MEM32(dpc+16);
        MEM32(g_esp+12)=elapsed;
        MEM32(g_esp+16)=elapsed>>32;
        cb();
        irql=old;
        g_regs=saved;
    }
}
