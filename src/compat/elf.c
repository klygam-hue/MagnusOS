#include "kernel.h"
#include "linux_compat.h"
typedef struct __attribute__((packed)) {
    uint8_t ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstr;
} Header;
typedef struct __attribute__((packed)) {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
} Program;
static int file_range(uint64_t offset, uint64_t bytes, size_t size) {
    return offset <= size && bytes <= size - offset;
}
static int user_range(uint64_t address, uint64_t size) {
    return address >= LX_LOW && address < LX_HIGH && size <= LX_HIGH - address;
}
int lx_elf_inspect(const void *bytes, size_t size, uint16_t machine, LxImage *out) {
    if (!out) {
        return -22;
    }
    memset(out, 0, sizeof(*out));
    if (!bytes || size < sizeof(Header)) {
        return -8;
    }
    Header h;
    memcpy(&h, bytes, sizeof(h));
    if (memcmp(h.ident, "\177ELF", 4) || h.ident[4] != 2 || h.ident[5] != 1 || h.ident[6] != 1 ||
        (h.ident[7] != 0 && h.ident[7] != 3) || h.type != 2 || h.version != 1 || h.ehsize != 64 ||
        h.phentsize != 56 || !h.phnum || h.phnum > 64 ||
        !file_range(h.phoff, (uint64_t)h.phnum * 56, size)) {
        return -8;
    }
    if ((h.machine != 62 && h.machine != 183) || (machine && machine != h.machine)) {
        return -8;
    }
    if(h.machine==183 && (h.entry&3)) return -8;
    LxImage result = {0};
    result.entry = h.entry;
    result.machine = h.machine;
    result.phnum = h.phnum;
    const uint8_t *data = bytes;
    for (unsigned i = 0; i < h.phnum; ++i) {
        Program p;
        memcpy(&p, data + h.phoff + i * 56, sizeof(p));
        if (p.type == 2 || p.type == 3 || p.type == 7) {
            return -95; /* Dynamic linking and TLS require a separate implementation. */
        }
        if (p.type == 0x6474e551 && (p.flags & LX_EXEC)) {
            return -13;
        }
        if (p.type == 1 && p.filesz > p.memsz) {
            return -8;
        }
        if (p.type != 1 || !p.memsz) {
            continue;
        }
        if (result.count == LX_SEGMENTS || p.filesz > p.memsz ||
            !file_range(p.offset, p.filesz, size) || !user_range(p.vaddr, p.memsz) ||
            (p.flags & ~7u) || !(p.flags & LX_READ) ||
            (p.flags & (LX_WRITE | LX_EXEC)) == (LX_WRITE | LX_EXEC) ||
            (p.align > 1 &&
             ((p.align & (p.align - 1)) || (p.vaddr % p.align) != (p.offset % p.align)))) {
            return -8;
        }
        uint64_t first = p.vaddr & ~4095ull, last = (p.vaddr + p.memsz + 4095) & ~4095ull;
        for (unsigned j = 0; j < result.count; ++j) {
            LxSegment *other = &result.segment[j];
            uint64_t a = other->address & ~4095ull,
                     b = (other->address + other->memory_size + 4095) & ~4095ull;
            if (first < b && a < last) {
                return -8;
            }
        }
        result.segment[result.count++] = (LxSegment){p.offset, p.vaddr, p.filesz, p.memsz, p.flags};
        if (p.vaddr + p.memsz > result.brk) {
            result.brk = p.vaddr + p.memsz;
        }
        if (h.phoff >= p.offset && (uint64_t)h.phnum * 56 <= p.filesz &&
            h.phoff - p.offset <= p.filesz - (uint64_t)h.phnum * 56) {
            result.phdr = p.vaddr + h.phoff - p.offset;
        }
    }
    int executable = 0;
    for (unsigned i = 0; i < result.count; ++i) {
        const LxSegment *s = &result.segment[i];
        if ((s->flags & LX_EXEC) && h.entry >= s->address && h.entry - s->address < s->file_size) {
            executable = 1;
        }
    }
    if (!executable || !result.count) {
        return -8;
    }
    result.brk = (result.brk + 4095) & ~4095ull;
    *out = result;
    return 0;
}
