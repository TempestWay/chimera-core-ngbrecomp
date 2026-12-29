// SPDX-License-Identifier: GPL-3.0-or-later
// Single-threaded startup probe. Stop at an unsupported call instead of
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
static uint32_t last, calls;
static char result[128];

_Noreturn void halt_at(const char *reason, uint32_t id) {
    snprintf(result,sizeof result,"%s %08X  /  last %08X  /  calls %u",reason,id,last,calls);
    longjmp(exit_point,1);
}

int recomp_capture_entry(uint32_t va) {
    last=va;
    if (++calls>100000) halt_at("Budget",va);
    return 0;
}
void recomp_spin_pause(uint32_t va) {halt_at("Spin",va);}
void recomp_unimpl(const char *s,uint32_t va) {halt_at("Instruction",va);}
void recomp_icall_fail_log(uint32_t va) {halt_at("Indirect",va);}
void recomp_icall_not_code_log(uint32_t va) {halt_at("Target",va);}
void recomp_debug_service(uint32_t svc,uint32_t arg) {halt_at("Debug",svc);}
uint32_t xbox_PortIn(uint32_t p,int n) {halt_at("Port read",p);}
void xbox_PortOut(uint32_t p,uint32_t v,int n) {halt_at("Port write",p);}
recomp_func_t recomp_lookup_manual(uint32_t va) {return NULL;}
recomp_func_t recomp_lookup_kernel(uint32_t va) {
    if (va>=0x80000000u) halt_at("Kernel ordinal",va&0x7fffffff);
    return NULL;
}

const char *boot(uint8_t *memory) {
    g_xbox_mem_offset=(ptrdiff_t)memory;
    g_regs=(RecompRegs){.r_fs_base=0x4000,.r_fp_control_word=0x037f,.r_fp_cc=0x4000,.r_esp=0xf7fff0};
    MEM32(0x4000)=0xffffffff;
    MEM32(0x4018)=0x4000;
    if (!setjmp(exit_point)) {
        recomp_func_t entry=recomp_lookup(0x0032b385);
        if (!entry) halt_at("Missing entry",0x0032b385);
        entry();
        halt_at("Returned",g_eax);
    }
    return result;
}
uint64_t xbox_ReadTimeStampCounter(void) {static uint64_t ticks;return ticks+=733;}
