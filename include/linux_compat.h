#ifndef MAGNUS_LINUX_COMPAT_H
#define MAGNUS_LINUX_COMPAT_H
#include <stddef.h>
#include <stdint.h>
#include "updates.h"
#ifdef __cplusplus
extern "C" {
#endif
#define LX_SEGMENTS 16
#define LX_LOW 0x200000ull
#define LX_HIGH 0x40000000ull
#define LX_READ 4u
#define LX_WRITE 2u
#define LX_EXEC 1u
#define LX_MAX_PROCESSES 4u
#define LX_TASK_SLOTS (LX_MAX_PROCESSES + 1u)
#define LX_SLICE_YIELD (-4096)
typedef struct {
    uint64_t offset, address, file_size, memory_size;
    uint32_t flags;
} LxSegment;
typedef struct {
    uint16_t machine;
    uint64_t entry, phdr, phnum, brk;
    unsigned count;
    LxSegment segment[LX_SEGMENTS];
} LxImage;
/* Validate before allocating pages or modifying the process. */
int lx_elf_inspect(const void *bytes, size_t size, uint16_t machine, LxImage *out);
typedef struct {
    const char *path;
    const uint8_t *data;
    size_t size;
    uint8_t sha256[32];
    ReleaseVersion version;
} InitFile;
extern const InitFile init_files[];
extern const size_t init_file_count;
const InitFile *initfs_find(const char *path);
int lx_run(const char *path, unsigned argc, char **argv);
enum { LX_READY = 1, LX_PAUSED, LX_EXITED };
typedef struct {
    const char *path;
    uint64_t cpu_ticks;
    unsigned pid, state, mapped_pages, priority, limit;
    int status;
} LxTaskInfo;
enum { LX_TASK_PAUSE, LX_TASK_RESUME, LX_TASK_KILL, LX_TASK_PRIORITY, LX_TASK_LIMIT };
int lx_spawn(const char *path, unsigned argc, char **argv);
int lx_restart(unsigned pid);
int lx_foreground(unsigned pid);
int lx_schedule(void);
void lx_session_end(void);
int lx_task_info(unsigned slot, LxTaskInfo *out);
uint64_t lx_cpu_ticks_total(void);
int lx_task_control(unsigned pid, unsigned action, unsigned value);
int lx_task_log(unsigned pid, void (*emit)(char));
void linux_command(unsigned argc, char **argv);
int lx_process_active(void);
unsigned lx_time_limit(void);
int lx_set_time_limit(unsigned seconds);
void lx_stop(int status) __attribute__((noreturn));
int64_t lx_syscall(uint64_t number, const uint64_t args[6]);
int lx_slice_expired(void);
void lx_tick(void);
int lx_user_fault(uint64_t vector, uint64_t address);
/* Platform code maps only explicitly allocated user pages. */
int lx_arch_supported(void);
void lx_arch_select(unsigned slot);
int lx_arch_prepare(void);
int lx_arch_map(uint64_t address, void *physical, unsigned flags);
int lx_arch_protect(uint64_t address, unsigned flags);
void lx_arch_unmap(uint64_t address);
void lx_arch_destroy(void);
int lx_arch_enter(uint64_t entry, uint64_t stack);
void lx_arch_leave(int status) __attribute__((noreturn));
int lx_arch_tls(uint64_t address);
#ifdef __cplusplus
}
#endif
#endif
