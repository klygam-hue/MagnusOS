#include "kernel.h"
namespace {
constexpr uint64_t nx = 1ull << 63;
alignas(4096) uint64_t low_pages[512];
extern "C" uint64_t page_directory[];
extern "C" uint64_t pdpt[];
alignas(4096) uint64_t display_directory[512];
extern "C" char __text_start[], __text_end[], __ro_start[], __ro_end[], stack_guard[], stack_top[];
/* Каждый аварийный стек имеет собственную непредставленную нижнюю страницу. */
alignas(4096) uint8_t fault_stacks[3][12288];
struct __attribute__((packed)) TSS {
    uint32_t reserved0; uint64_t rsp[3]; uint64_t reserved1;
    uint64_t ist[7]; uint64_t reserved2; uint16_t reserved3, iomap;
};
static_assert(sizeof(TSS) == 104);
TSS tss;
alignas(16) uint64_t gdt[7];
bool inside(uintptr_t p, const char *a, const char *b) {
    return p >= reinterpret_cast<uintptr_t>(a) && p < reinterpret_cast<uintptr_t>(b);
}
}
extern "C" void protection_init() {
    uint32_t a,b,c,d;
    __asm__ volatile("cpuid" : "=a"(a),"=b"(b),"=c"(c),"=d"(d) : "a"(0x80000001),"c"(0));
    if (!(d & (1u << 20))) panic("CPU requires NX support");
    /* Сначала разрешаем NXE, затем помещаем NX в таблицы страниц. */
    __asm__ volatile("rdmsr" : "=a"(a),"=d"(d) : "c"(0xc0000080));
    a |= 1u << 11;
    __asm__ volatile("wrmsr" : : "a"(a),"d"(d),"c"(0xc0000080) : "memory");
    for (unsigned i=0; i<512; ++i) {
        uintptr_t address = uintptr_t(i) * 4096;
        uint64_t flags = 3 | nx;
        if (inside(address,__text_start,__text_end)) flags = 1;
        else if (inside(address,__ro_start,__ro_end)) flags = 1 | nx;
        low_pages[i] = address | flags;
    }
    low_pages[0] = 0;
    low_pages[reinterpret_cast<uintptr_t>(stack_guard)/4096] = 0;
    for (unsigned i=0; i<3; ++i) {
        low_pages[reinterpret_cast<uintptr_t>(fault_stacks[i])/4096] = 0;
        tss.ist[i] = reinterpret_cast<uintptr_t>(fault_stacks[i]+12288);
    }
    tss.rsp[0] = reinterpret_cast<uintptr_t>(stack_top);
    tss.iomap = sizeof(TSS); // Нет разрешений I/O для будущего ring 3.
    uintptr_t base = reinterpret_cast<uintptr_t>(&tss);
    gdt[1]=0x00af9a000000ffff; gdt[2]=0x00cf92000000ffff;
    gdt[3]=0x00affa000000ffff; gdt[4]=0x00cff2000000ffff;
    gdt[5]=(sizeof(TSS)-1) | ((base & 0xffffff) << 16) | (0x89ull << 40) | ((base >> 24 & 255) << 56);
    gdt[6]=base >> 32;
    struct __attribute__((packed)) { uint16_t limit; uintptr_t address; } gdtr{sizeof(gdt)-1,reinterpret_cast<uintptr_t>(gdt)};
    __asm__ volatile("lgdt %0" : : "m"(gdtr) : "memory");
    uint16_t selector=40;
    __asm__ volatile("ltr %0" : : "r"(selector) : "memory");
    page_directory[0] = reinterpret_cast<uintptr_t>(low_pages) | 3;
    for (unsigned i=1; i<512; ++i) page_directory[i] |= nx;
    uintptr_t cr0, cr3;
    __asm__ volatile("mov %%cr0,%0" : "=r"(cr0));
    cr0 |= 1u << 16; // WP действует и в ring 0.
    __asm__ volatile("mov %0,%%cr0" : : "r"(cr0) : "memory");
    __asm__ volatile("mov %%cr3,%0" : "=r"(cr3));
    __asm__ volatile("mov %0,%%cr3" : : "r"(cr3) : "memory");
}
extern "C" void protection_user_stack(uintptr_t top) { tss.rsp[0]=top; }
extern "C" void *protection_map_framebuffer(uint64_t address,size_t bytes) {
    if(address<0x40000000ull || !bytes || bytes>32*1024*1024 || address>=0x100000000ull || bytes>0x100000000ull-address) return nullptr;
    uint64_t start=address&~0x1fffffull;
    size_t count=(address-start+bytes+0x1fffff)/0x200000;
    for(size_t i=0;i<count;++i) display_directory[i]=(start+i*0x200000)|0x9b|(1ull<<63);
    pdpt[2]=reinterpret_cast<uintptr_t>(display_directory)|3;
    uintptr_t cr3;
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));
    __asm__ volatile("mov %0,%%cr3"::"r"(cr3):"memory");
    return reinterpret_cast<void *>(0x80000000ull+address-start);
}
