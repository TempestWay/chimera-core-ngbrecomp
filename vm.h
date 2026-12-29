// SPDX-License-Identifier: GPL-3.0-or-later
// Initial Xbox heap. The image, TLS and startup stack occupy the low pages.
#define PAGE 4096u
#define PAGES 16384u
#define FIRST (0xf80000u/PAGE)
static uint16_t owner[PAGES];
static uint32_t protection[PAGES];
static uint8_t committed[PAGES];

static unsigned first_free(unsigned count) {
    unsigned free_pages=0;
    for (unsigned i=FIRST;i<PAGES;i++) {
        free_pages=owner[i]?0:free_pages+1;
        if (free_pages==count) return i+1-count;
    }
    return 0;
}

static void vm_alloc(void) {
    uint32_t bp=arg(0), sp=arg(2), type=arg(3), prot=arg(4);
    if (!bp || !sp) return finish(0xc000000d,5);
    uint32_t addr=MEM32(bp), size=MEM32(sp);
    if (!size || (uint64_t)addr+size>PAGE*PAGES) return finish(0xc0000017,5);
    unsigned n=((addr%PAGE)+size+PAGE-1)/PAGE;
    unsigned base=addr?addr/PAGE:first_free(n);
    if (base<FIRST || base+n>PAGES) return finish(0xc0000017,5);
    unsigned id=owner[base];
    if (id && (type&0x2000)) return finish(0xc0000018,5);
    for (unsigned i=base;i<base+n;i++)
        if (owner[i]!=id) return finish(0xc0000018,5);
    for (unsigned i=base;i<base+n;i++) {
        owner[i]=id?id:base;
        protection[i]=prot;
        if ((type&0x1000) && !committed[i]) {
            memset((void*)XBOX_PTR(i*PAGE),0,PAGE);
            committed[i]=1;
        }
    }
    MEM32(bp)=base*PAGE;
    MEM32(sp)=n*PAGE;
    finish(0,5);
}

static void vm_free(void) {
    uint32_t bp=arg(0),sp=arg(1),type=arg(2);
    if (!bp || !sp) return finish(0xc000000d,3);
    unsigned base=MEM32(bp)/PAGE;
    if (base<FIRST || base>=PAGES || !owner[base]) return finish(0xc000000d,3);
    unsigned id=owner[base],end=base;
    while (end<PAGES && owner[end]==id) end++;
    if (type&0x8000) {
        if (id!=base) return finish(0xc000000d,3);
    } else {
        uint64_t count=((uint64_t)MEM32(sp)+PAGE-1)/PAGE;
        if (count>end-base) return finish(0xc000000d,3);
        if (count) end=base+count;
    }
    for (unsigned i=base;i<end;i++) {
        committed[i]=0;
        if (type&0x8000) owner[i]=protection[i]=0;
    }
    MEM32(bp)=base*PAGE;
    MEM32(sp)=(end-base)*PAGE;
    finish(0,3);
}

static void vm_query(void) {
    unsigned base=arg(0)/PAGE, out=arg(1);
    if (!out || base>=PAGES) return finish(0xc000000d,2);
    unsigned end=base+1;
    while (end<PAGES && (end<FIRST)==(base<FIRST) && owner[end]==owner[base]
           && committed[end]==committed[base] && protection[end]==protection[base]) end++;
    uint32_t state=(base<FIRST || committed[base])?0x1000:owner[base]?0x2000:0x10000;
    uint32_t prot=base<FIRST?4:protection[base];
    MEM32(out)=base*PAGE;
    MEM32(out+4)=(base<FIRST?base:owner[base])*PAGE;
    MEM32(out+8)=prot;
    MEM32(out+12)=(end-base)*PAGE;
    MEM32(out+16)=state;
    MEM32(out+20)=state==0x1000?prot:0;
    MEM32(out+24)=state==0x10000?0:0x20000;
    finish(0,2);
}

static uint8_t persistent[PAGES];
static uint32_t allocate_pages(uint32_t bytes,uint32_t low,uint32_t high,uint32_t align,uint32_t prot) {
    if (!bytes || bytes>PAGES*PAGE || (align&(align-1))) return 0;
    unsigned n=(bytes+PAGE-1)/PAGE;
    unsigned run=0;
    for (unsigned i=PAGES;i-->FIRST;) {
        if (i*PAGE<low) break;
        if (owner[i] || (uint64_t)i*PAGE+bytes-1>high) {
            if (owner[i]) run=0;
            else run++;
            continue;
        }
        run++;
        if (run<n || (align && (i*PAGE)%align)) continue;
        for (unsigned j=i;j<i+n;j++) {
            owner[j]=i;
            protection[j]=prot;
            committed[j]=1;
        }
        memset((void*)XBOX_PTR(i*PAGE),0,n*PAGE);
        return i*PAGE;
    }
    return 0;
}
static void alloc_contiguous(void) {finish(allocate_pages(arg(0),0,UINT32_MAX,PAGE,4),1);}
static void alloc_extended(void) {finish(allocate_pages(arg(0),arg(1),arg(2),arg(3),arg(4)),5);}
static void alloc_pool(void) {finish(allocate_pages(arg(0),0,UINT32_MAX,PAGE,4),2);}
static void release_pages(void) {
    unsigned base=arg(0)/PAGE;
    if (base>=FIRST && base<PAGES && owner[base]==base)
        for (unsigned i=base;i<PAGES && owner[i]==base;i++)
            owner[i]=protection[i]=committed[i]=persistent[i]=0;
    finish(0,1);
}
static void allocation_size(void) {
    unsigned base=arg(0)/PAGE,n=0;
    if (base>=FIRST && base<PAGES && owner[base])
        while (base+n<PAGES && owner[base+n]==owner[base]) n++;
    finish(n*PAGE,1);
}
static void persist_pages(void) {
    unsigned base=arg(0)/PAGE;
    for (unsigned i=base;i<PAGES && (i-base)*PAGE<arg(1);i++)
        persistent[i]=!!arg(2);
    finish(0,3);
}
static void physical_address(void) {finish(arg(0)&0x3ffffff,1);}
static void query_protection(void) {
    unsigned p=arg(0)/PAGE;
    finish(p<FIRST?4:p<PAGES?protection[p]:0,1);
}
static void set_protection(void) {
    unsigned p=arg(0)/PAGE;
    for (unsigned i=p;i<PAGES && (i-p)*PAGE<arg(1);i++) protection[i]=arg(2);
    finish(0,3);
}
