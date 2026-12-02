#include "kernel.h"
#define PAGE_SIZE 4096u
#ifdef MAGNUS_ARM64
/* Только собственный резерв внутри Image, без захвата RAM загрузчика/прошивки. */
#define PAGE_COUNT 256u
_Alignas(4096) static uint8_t page_pool[PAGE_COUNT * PAGE_SIZE];
#else
#define PAGE_COUNT (1024u * 1024u * 1024u / PAGE_SIZE)
#endif
#define HEAP_SIZE (128u * 1024u)
/* Карта BIOS E820, которую сохранил наш загрузчик. */
typedef struct __attribute__((packed)) { uint64_t base, length; uint32_t type, attrs; } E820;
static uint8_t usable[PAGE_COUNT / 8], allocated[PAGE_COUNT / 8];
static uint64_t free_pages, total_pages;
static unsigned next_page;
_Alignas(16) static uint8_t heap[HEAP_SIZE];
typedef struct Block { size_t size; struct Block *next; uint64_t free, magic; } Block;
static Block *first;
#define BLOCK_MAGIC 0x4d41474e55534f53ull
static int bit(const uint8_t *map, unsigned i) { return (map[i / 8] >> (i % 8)) & 1; }
static void setbit(uint8_t *map, unsigned i, int value) {
    if (value) map[i / 8] |= (uint8_t)(1u << (i % 8));
    else map[i / 8] &= (uint8_t)~(1u << (i % 8));
}
void memory_init(void) {
#ifdef MAGNUS_ARM64
    memset(usable,255,sizeof(usable));
#else
    const uint32_t count = *(const volatile uint32_t *)0x5000;
    const E820 *entries = (const E820 *)0x5004;
    if (!count || count > 64) panic("BIOS E820 memory map unavailable");
    const uint32_t reserved_end = 0x400000;
    for (uint32_t e = 0; e < count; ++e) {
        E820 region = entries[e];
        if (region.type != 1 || !(region.attrs & 1) || !region.length) continue;
        uint64_t end = region.base + region.length;
        if (end < region.base || end > 0x40000000ull) end = 0x40000000ull;
        uint64_t start = region.base;
        if (start < reserved_end) start = reserved_end;
        if (start >= end) continue;
        start = (start + PAGE_SIZE - 1) / PAGE_SIZE;
        end /= PAGE_SIZE;
        for (unsigned i = (unsigned)start; i < end; ++i) setbit(usable, i, 1);
    }
    /* При пересечении записей зарезервированная область всегда приоритетнее. */
    for (uint32_t e = 0; e < count; ++e) {
        E820 region = entries[e];
        if (region.type == 1 && (region.attrs & 1)) continue;
        if (region.base >= 0x40000000ull || !region.length) continue;
        uint64_t end = region.base + region.length;
        if (end < region.base || end > 0x40000000ull) end = 0x40000000ull;
        unsigned last = (unsigned)((end + PAGE_SIZE - 1) / PAGE_SIZE);
        for (unsigned i = (unsigned)(region.base / PAGE_SIZE); i < last; ++i) setbit(usable, i, 0);
    }
#endif
    for (unsigned i = 0; i < PAGE_COUNT; ++i) total_pages += bit(usable, i);
    free_pages = total_pages;
#ifdef MAGNUS_ARM64
    next_page = 0;
#else
    next_page = (reserved_end + PAGE_SIZE - 1) / PAGE_SIZE;
#endif
    first = (Block *)heap;
    *first = (Block){HEAP_SIZE - sizeof(Block), 0, 1, BLOCK_MAGIC};
}
uint64_t memory_free_pages(void) { return free_pages; }
uint64_t memory_total_pages(void) { return total_pages; }
void *page_alloc(void) {
    if (!free_pages) return 0;
    for (unsigned n = 0; n < PAGE_COUNT; ++n) {
        unsigned i = (next_page + n) % PAGE_COUNT;
        if (bit(usable, i) && !bit(allocated, i)) {
            setbit(allocated, i, 1); --free_pages; next_page = (i + 1) % PAGE_COUNT;
#ifdef MAGNUS_ARM64
            void *result = page_pool + (size_t)i * PAGE_SIZE;
#else
            void *result = (void *)((uintptr_t)i * PAGE_SIZE);
#endif
            memset(result, 0, PAGE_SIZE);
            return result;
        }
    }
    return 0;
}
int page_free(void *page) {
    uintptr_t address = (uintptr_t)page;
#ifdef MAGNUS_ARM64
    if(address<(uintptr_t)page_pool || address>=(uintptr_t)page_pool+sizeof(page_pool)) return 0;
    address-=(uintptr_t)page_pool;
#endif
    if (address % PAGE_SIZE || address >= 0x40000000ull) return 0;
    unsigned i = (unsigned)(address / PAGE_SIZE);
    if (!bit(usable, i) || !bit(allocated, i)) return 0;
    setbit(allocated, i, 0); ++free_pages;
    return 1;
}
#ifndef MAGNUS_ARM64
/* Смежные страницы нужны для чтения текстур как единого массива. */
void *page_alloc_run(unsigned count) {
    if (!count || count > free_pages) return 0;
    unsigned run = 0;
    for (unsigned i = 0; i < PAGE_COUNT; ++i) {
        if (!bit(usable, i) || bit(allocated, i)) {
            run = 0;
            continue;
        }
        if (++run != count) continue;
        unsigned start = i + 1 - count;
        for (unsigned j = start; j <= i; ++j) setbit(allocated, j, 1);
        free_pages -= count;
        void *data = (void *)((uintptr_t)start * PAGE_SIZE);
        memset(data, 0, (size_t)count * PAGE_SIZE);
        return data;
    }
    return 0;
}
#endif
void *kmalloc(size_t bytes) {
    if (!bytes || bytes > HEAP_SIZE - sizeof(Block)) return 0;
    bytes = (bytes + 15) & ~(size_t)15;
    for (Block *b = first; b; b = b->next) {
        if (!b->free || b->size < bytes) continue;
        if (b->size >= bytes + sizeof(Block) + 16) {
            Block *next = (Block *)((uint8_t *)(b + 1) + bytes);
            *next = (Block){b->size - bytes - sizeof(Block), b->next, 1, BLOCK_MAGIC};
            b->next = next; b->size = bytes;
        }
        b->free = 0;
        memset(b + 1, 0, b->size); // Новый владелец не получает старые данные.
        return b + 1;
    }
    return 0;
}
void kfree(void *ptr) {
    if (!ptr) return;
    Block *found = 0;
    for (Block *b = first; b; b = b->next) if (b + 1 == ptr) { found = b; break; }
    if (!found || found->free || found->magic != BLOCK_MAGIC) panic("Invalid heap free");
    /* volatile не позволяет оптимизатору удалить очистку освобождаемого блока. */
    volatile uint8_t *bytes = (volatile uint8_t *)(found + 1);
    for (size_t i = 0; i < found->size; ++i) bytes[i] = 0;
    found->free = 1;
    for (Block *b = first; b && b->next;) {
        if (b->free && b->next->free) {
            b->size += sizeof(Block) + b->next->size; b->next = b->next->next;
        } else b = b->next;
    }
}
size_t heap_free_bytes(void) {
    size_t total = 0;
    for (Block *b = first; b; b = b->next) if (b->free) total += b->size;
    return total;
}
int memory_selftest(void) {
    uint64_t pages = free_pages;
    size_t bytes = heap_free_bytes();
    uint8_t *p = page_alloc(), *q = page_alloc();
    int ok = p && q && p != q && free_pages + 2 == pages;
    if (p && q) { p[0] = 0x55; q[4095] = 0xaa; ok &= p[0] == 0x55 && q[4095] == 0xaa; }
    if (p) ok &= page_free(p) && !page_free(p);
    if (q) ok &= page_free(q);
    ok &= !page_free((void *)0x10000) && free_pages == pages;
    void *a = kmalloc(33), *b = kmalloc(2048), *c = kmalloc(8192);
    ok &= a && b && c && !((uintptr_t)a & 15);
    if (a) memset(a, 0x11, 33);
    kfree(b); kfree(a); kfree(c);
    uint8_t *fresh = kmalloc(33);
    if (!fresh) ok = 0;
    else for (size_t i=0; i<33; ++i) ok &= fresh[i] == 0;
    kfree(fresh);
    ok &= heap_free_bytes() == bytes && !kmalloc(HEAP_SIZE) && !kmalloc((size_t)-1);
    return ok;
}

