#include "arm64_boot.h"
#include "arm64_mmu.h"
#include "kernel.h"
_Alignas(16384) static ArmPageMap map;
extern char __text_start[],__text_end[],__ro_start[],__ro_end[],__data_start[],__image_end[],stack_guard[];
int arm_mmu_init(void) {
    uint64_t features; __asm__ volatile("mrs %0,id_aa64mmfr0_el1":"=r"(features));
    unsigned granule=(unsigned)(features>>20)&15,pa=(unsigned)features&15;
    if((granule!=1 && granule!=2) || pa>6) return 0;
    static const unsigned pa_bits[]={32,36,40,42,44,48,48};
    uint64_t limit=1ull<<pa_bits[pa];
    if((uintptr_t)__image_end>limit ||
       (arm_boot.fb.format && (arm_boot.fb.address>=limit || arm_boot.fb.bytes>limit-arm_boot.fb.address)) ||
       (arm_boot.uart && (arm_boot.uart>=limit || 0x100>limit-arm_boot.uart))) return 0;
    arm_map_init(&map);
    if(!arm_map_range(&map,(uintptr_t)__text_start,__text_end-__text_start,ARM_NORMAL|ARM_RO|(1ull<<54)) ||
       !arm_map_range(&map,(uintptr_t)__ro_start,__ro_end-__ro_start,ARM_NORMAL|ARM_RO|ARM_XN) ||
       !arm_map_range(&map,(uintptr_t)__data_start,stack_guard-__data_start,ARM_NORMAL|ARM_XN) ||
       !arm_map_range(&map,(uintptr_t)stack_guard+16384,__image_end-stack_guard-16384,ARM_NORMAL|ARM_XN)) return 0;
    if(arm_boot.fb.format && !arm_map_range(&map,arm_boot.fb.address,arm_boot.fb.bytes,ARM_NOCACHE|ARM_XN)) return 0;
    if(arm_boot.uart && !arm_map_range(&map,arm_boot.uart,0x100,ARM_DEVICE|ARM_XN)) return 0;
    uint64_t mair=0x4404ff,ttbr=(uintptr_t)map.table[0];
    uint64_t tcr=17ull|(1ull<<8)|(1ull<<10)|(3ull<<12)|(2ull<<14)|(17ull<<16)|(1ull<<23)|(1ull<<30)|((uint64_t)(pa>5?5:pa)<<32);
    __asm__ volatile("dsb sy\nmsr mair_el1,%0\nmsr tcr_el1,%1\nmsr ttbr0_el1,%2\nmsr ttbr1_el1,xzr\nisb\ntlbi vmalle1\ndsb sy\nisb"::"r"(mair),"r"(tcr),"r"(ttbr):"memory");
    uint64_t control; __asm__ volatile("mrs %0,sctlr_el1":"=r"(control));
    /* WXN: writable memory cannot execute; SA/SA0: stack alignment. */
    control|=1ull|4ull|8ull|16ull|4096ull|(1ull<<19);
    __asm__ volatile("msr sctlr_el1,%0\nisb"::"r"(control):"memory");
    return 1;
}
