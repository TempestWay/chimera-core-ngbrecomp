#include <stdint.h>
#include <string.h>
#include <assert.h>
static uint32_t mem[1<<24],args[5],status;
#define MEM32(p) mem[(p)/4]
#define XBOX_PTR(p) (&MEM32(p))
static unsigned arg(unsigned n) {return args[n];}
static void finish(unsigned code,unsigned n) {status=code;}
#include "vm.h"

int main(void) {
    args[0]=4;
    args[2]=8;
    args[3]=0x2000;
    args[4]=4;
    MEM32(8)=5000;
    vm_alloc();
    assert(!status && MEM32(4)==FIRST*PAGE && MEM32(8)==2*PAGE);
    vm_alloc();
    assert(status==0xc0000018);
    args[3]=0x1000;
    MEM32(8)=1;
    vm_alloc();
    assert(!status && committed[FIRST] && !committed[FIRST+1]);
    MEM32(FIRST*PAGE)=55;
    vm_alloc();
    assert(!status && MEM32(FIRST*PAGE)==55);
    args[0]=FIRST*PAGE;
    args[1]=32;
    vm_query();
    assert(!status && MEM32(44)==PAGE && MEM32(48)==0x1000);
    args[0]=4;
    args[1]=8;
    args[2]=0x8000;
    vm_free();
    assert(!status && !owner[FIRST] && !owner[FIRST+1]);
    vm_free();
    assert(status==0xc000000d);
    assert(!allocate_pages(0,0,UINT32_MAX,0,4));
    assert(!allocate_pages(8192,FIRST*PAGE,(FIRST+1)*PAGE-1,PAGE,4));
    unsigned addr=allocate_pages(8192,0,UINT32_MAX,65536,4);
    assert(addr && !(addr%65536));
    assert(!allocate_pages(8192,addr,addr+8191,PAGE,4));
    args[0]=addr;
    release_pages();
    assert(allocate_pages(8192,addr,addr+8191,PAGE,4)==addr);
    return 0;
}

