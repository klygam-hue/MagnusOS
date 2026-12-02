#include "arm64_mmu.h"
#include "kernel.h"
#define ADDRESS 0x0000ffffffffc000ull
void arm_map_init(ArmPageMap *m) { memset(m,0,sizeof(*m)); m->used=((uintptr_t)m&16383)?0:1; }
static uint64_t *child(ArmPageMap *m,uint64_t *entry) {
    if(!*entry) {
        if(m->used==ARM_TABLES) return 0;
        *entry=((uintptr_t)m->table[m->used++]&ADDRESS)|3;
    }
    if((*entry&3)!=3) return 0;
    uintptr_t p=(uintptr_t)(*entry&ADDRESS),first=(uintptr_t)m->table,last=first+m->used*16384;
    if(p<first || p>=last || (p&16383)) return 0;
    return (uint64_t *)p;
}
int arm_map_range(ArmPageMap *m,uint64_t address,uint64_t bytes,uint64_t flags) {
    if(!m || !m->used || !bytes || address<ARM_PAGE || address>=(1ull<<47) || bytes>(1ull<<47)-address) return 0;
    if(flags&~(ARM_RO|ARM_XN|ARM_NORMAL|(7ull<<2))) return 0;
    if(!(flags&ARM_RO) && !(flags&(1ull<<53))) return 0; /* W^X обязателен. */
    uint64_t end=(address+bytes+ARM_PAGE-1)&~(ARM_PAGE-1);
    for(uint64_t p=address&~(ARM_PAGE-1);p<end;p+=ARM_PAGE) {
        uint64_t *l2=child(m,&m->table[0][(p>>36)&2047]); if(!l2) return 0;
        uint64_t *l3=child(m,&l2[(p>>25)&2047]); if(!l3) return 0;
        uint64_t descriptor=p|flags|0x403;
        uint64_t *slot=&l3[(p>>14)&2047];
        if(*slot && *slot!=descriptor) return 0;
        *slot=descriptor;
    }
    return 1;
}
uint64_t arm_map_lookup(const ArmPageMap *m,uint64_t address) {
    if(!m || address>=(1ull<<47)) return 0;
    const uint64_t *table=m->table[0];
    unsigned shifts[]={36,25,14};
    for(unsigned i=0;i<3;++i) {
        uint64_t e=table[(address>>shifts[i])&2047];
        if((e&3)!=3) return 0;
        if(i==2) return e;
        uintptr_t p=(uintptr_t)(e&ADDRESS),first=(uintptr_t)m->table;
        if(p<first || p>=first+m->used*16384 || (p&16383)) return 0;
        table=(const uint64_t *)p;
    }
    return 0;
}
