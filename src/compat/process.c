#include "display.h"
#include "accounts.h"
#include "antivirus.h"
#include "kernel.h"
#include "linux_compat.h"
#include "process_manager.h"
#define MAX_PAGES 2048u
#define PAGE 4096ull
#define STACK_TOP (LX_HIGH - 0x10000)
#define STACK_BYTES (16 * PAGE)
#define IO_LIMIT 4096u
#define ARGUMENT_BYTES 1024u
#define LOG_BYTES 1024u
typedef struct {
    uint8_t *physical;
    uint32_t address, flags;
} UserPage;
typedef struct {
    const InitFile *file;
    uint64_t offset;
    unsigned type, access;
} FileDescriptor;
static unsigned time_limit = 10;
static unsigned next_pid = 100, next_slot;
static uint64_t cpu_ticks_total;
typedef struct {
    UserPage memory[MAX_PAGES];
    FileDescriptor files[16];
    const char *path;
    char arguments[ARGUMENT_BYTES], log[LOG_BYTES];
    uint16_t offsets[12];
    unsigned pid, state, argc, mapped_pages, log_head, log_size, priority, limit;
    int status, foreground, interrupted;
    uint64_t entry, stack, cpu_ticks, started, last_present;
    uint64_t heap_base, heap_end, next_mapping, framebuffer;
    size_t framebuffer_bytes;
} Process;
static Process processes[LX_TASK_SLOTS];
static Process *selected;
static int running;
static uint8_t input_queue[256];
static unsigned input_head, input_tail;
#define task (*selected)
#define pages (task.memory)
#define descriptors (task.files)
static UserPage *page_at(uint64_t address) {
    address &= ~(PAGE - 1);
    for (unsigned i = 0; i < MAX_PAGES; ++i) {
        if (pages[i].physical && pages[i].address == address) {
            return &pages[i];
        }
    }
    return 0;
}
static int valid_range(uint64_t address, uint64_t bytes) {
    return address >= LX_LOW && address < LX_HIGH && bytes <= LX_HIGH - address;
}
static void unmap(uint64_t address, uint64_t bytes) {
    for (uint64_t offset = 0; offset < bytes; offset += PAGE) {
        UserPage *p = page_at(address + offset);
        if (!p) {
            continue;
        }
        lx_arch_unmap(p->address);
        page_free(p->physical);
        memset(p, 0, sizeof(*p));
        --task.mapped_pages;
    }
}
static int map_memory(uint64_t address, uint64_t bytes, unsigned flags) {
    if ((address & (PAGE - 1)) || !bytes || (bytes & (PAGE - 1)) || !valid_range(address, bytes) ||
        bytes / PAGE > MAX_PAGES || ((flags & (LX_WRITE | LX_EXEC)) == (LX_WRITE | LX_EXEC))) {
        return -22;
    }
    if (bytes / PAGE > MAX_PAGES - task.mapped_pages) {
        return -12;
    }
    for (uint64_t offset = 0; offset < bytes; offset += PAGE) {
        if (page_at(address + offset)) {
            return -17;
        }
    }
    for (uint64_t offset = 0; offset < bytes; offset += PAGE) {
        UserPage *slot = 0;
        for (unsigned i = 0; i < MAX_PAGES; ++i) {
            if (!pages[i].physical) {
                slot = &pages[i];
                break;
            }
        }
        uint8_t *physical = page_alloc();
        if (!physical || !lx_arch_map(address + offset, physical, flags)) {
            if (physical) {
                page_free(physical);
            }
            unmap(address, offset);
            return -12;
        }
        *slot = (UserPage){physical, (uint32_t)(address + offset), flags};
        ++task.mapped_pages;
    }
    return 0;
}
static int check_user(uint64_t address, size_t size, int writing) {
    if (!size) {
        return 1;
    }
    if (!valid_range(address, size)) {
        return 0;
    }
    while (size) {
        UserPage *p = page_at(address);
        if (!p || !(p->flags & LX_READ) || (writing && !(p->flags & LX_WRITE))) {
            return 0;
        }
        size_t n = (size_t)(PAGE - address % PAGE);
        if (n > size) {
            n = size;
        }
        address += n;
        size -= n;
    }
    return 1;
}
static int copy_user(uint64_t address, void *buffer, size_t size, int writing) {
    if (!check_user(address, size, writing)) {
        return 0;
    }
    uint8_t *b = buffer;
    while (size) {
        UserPage *p = page_at(address);
        size_t n = (size_t)(PAGE - address % PAGE);
        if (n > size) {
            n = size;
        }
        if (writing) {
            memcpy(p->physical + address % PAGE, b, n);
        } else {
            memcpy(b, p->physical + address % PAGE, n);
        }
        address += n;
        b += n;
        size -= n;
    }
    return 1;
}
static int user_string(uint64_t address, char *out, size_t capacity) {
    for (size_t i = 0; i < capacity; ++i) {
        if (!copy_user(address + i, out + i, 1, 0)) {
            return 0;
        }
        if (!out[i]) {
            return 1;
        }
    }
    return 0;
}
static void present(void) {
    if (!task.framebuffer) {
        return;
    }
    uint8_t buffer[IO_LIMIT];
    for (size_t offset = 0; offset < task.framebuffer_bytes;) {
        size_t n = task.framebuffer_bytes - offset;
        if (n > sizeof(buffer)) {
            n = sizeof(buffer);
        }
        if (!copy_user(task.framebuffer + offset, buffer, n, 0)) {
            return;
        }
        display_write(offset, buffer, n);
        offset += n;
    }
}
int lx_process_active(void) { return running; }
unsigned lx_time_limit(void) { return time_limit; }
int lx_set_time_limit(unsigned seconds) {
    if (seconds > 3600) {
        return 0;
    }
    time_limit = seconds;
    return 1;
}
void lx_stop(int status) { lx_arch_leave(status); }
static uint64_t elapsed(void) { return timer_ticks() - task.started; }

int lx_slice_expired(void) {
    uint64_t ticks = running ? elapsed() : 0;
    return running && (ticks >= task.priority ||
                       (task.limit && task.cpu_ticks + ticks >= (uint64_t)task.limit * 100));
}

void lx_tick(void) {
    if (!running) {
        return;
    }
    if (task.interrupted) {
        lx_stop(130);
    }
    if (task.limit && task.cpu_ticks + elapsed() >= (uint64_t)task.limit * 100) {
        lx_stop(124);
    }
}
int lx_user_fault(uint64_t vector, uint64_t address) {
    (void)address;
    if (!running) {
        return 0;
    }
    lx_stop(vector == 6 ? 132 : 139);
}
static int put_stack(uint64_t *stack, const void *data, size_t bytes, uint64_t *location) {
    if (bytes > STACK_BYTES || *stack < STACK_TOP - STACK_BYTES + bytes) {
        return 0;
    }
    *stack -= bytes;
    if (!copy_user(*stack, (void *)data, bytes, 1)) {
        return 0;
    }
    if (location) {
        *location = *stack;
    }
    return 1;
}
static int build_stack(const char *path, unsigned argc, char **argv, const LxImage *image,
                       uint64_t *result) {
    uint64_t stack = STACK_TOP, arguments[12];
    if (!argc || argc > 12) {
        return 0;
    }
    for (unsigned i = argc; i--;) {
        size_t size = strlen(argv[i]) + 1;
        if (size > 256 || !put_stack(&stack, argv[i], size, &arguments[i])) {
            return 0;
        }
    }
    uint64_t name;
    if (!put_stack(&stack, path, strlen(path) + 1, &name)) {
        return 0;
    }
    uint64_t values[64];
    unsigned n = 0;
    values[n++] = argc;
    for (unsigned i = 0; i < argc; ++i) {
        values[n++] = arguments[i];
    }
    values[n++] = 0;
    values[n++] = 0; /* argv terminator and empty envp. */
#define AUX(key, value)                                                                            \
    do {                                                                                           \
        values[n++] = (key);                                                                       \
        values[n++] = (value);                                                                     \
    } while (0)
    AUX(3, image->phdr);
    AUX(4, 56);
    AUX(5, image->phnum);
    AUX(6, PAGE);
    AUX(9, image->entry);
    AUX(11, 1000);
    AUX(12, 1000);
    AUX(13, 1000);
    AUX(14, 1000);
    AUX(23, 0);
    AUX(31, name);
    AUX(0, 0);
#undef AUX
    stack = (stack - n * sizeof(uint64_t)) & ~15ull;
    if (!copy_user(stack, values, n * sizeof(uint64_t), 1)) {
        return 0;
    }
    *result = stack;
    return 1;
}
static void select_process(Process *process) {
    selected = process;
    lx_arch_select((unsigned)(process - processes));
}

static Process *find_process(unsigned pid) {
    for (unsigned i = 0; pid && i < LX_TASK_SLOTS; ++i) {
        if (processes[i].pid == pid) {
            return &processes[i];
        }
    }
    return 0;
}

static void release_memory(void) {
    for (unsigned i = 0; i < MAX_PAGES; ++i) {
        if (pages[i].physical) {
            lx_arch_unmap(pages[i].address);
            page_free(pages[i].physical);
            pages[i] = (UserPage){0};
        }
    }
    lx_arch_destroy();
    memset(descriptors, 0, sizeof(task.files));
    task.mapped_pages = 0;
    task.framebuffer = 0;
    task.framebuffer_bytes = 0;
}

static void finish(int status) {
    release_memory();
    task.foreground = 0;
    task.state = LX_EXITED;
    task.status = status;
}

static int spawn(const char *path, unsigned argc, char **argv, int replacing_live) {
    if (selected) {
        return -16;
    }
    if (!path || !argv || !argc || argc > 12) {
        return -22;
    }
    if (!lx_arch_supported()) {
        return -95;
    }
    size_t argument_bytes = 0;
    for (unsigned i = 0; i < argc; ++i) {
        if (!argv[i]) {
            return -22;
        }
        size_t bytes = strlen(argv[i]) + 1;
        if (bytes > 256 || bytes > ARGUMENT_BYTES - argument_bytes) {
            return -7;
        }
        argument_bytes += bytes;
    }
    const InitFile *file = initfs_find(path);
    if (!file) {
        return -2;
    }
    if (av_scan_initfs((size_t)(file - init_files), AV_LAUNCH).verdict != AV_NO_MATCH)
        return -13;
    LxImage image;
    int error = lx_elf_inspect(file->data, file->size, 62, &image);
    if (error) {
        return error;
    }
    Process *slot = 0;
    unsigned live = 0;
    for (unsigned i = 0; i < LX_TASK_SLOTS; ++i) {
        Process *candidate = &processes[i];
        if (candidate->state == LX_READY || candidate->state == LX_PAUSED) {
            ++live;
        } else if (!slot || candidate->pid < slot->pid) {
            slot = candidate;
        }
    }
    if (!slot || (!replacing_live && live >= LX_MAX_PROCESSES)) {
        return -11;
    }
    if (next_pid > 0x7fffffffu) {
        return -75;
    }
    select_process(slot);
    if (!lx_arch_prepare()) {
        selected = 0;
        return -12;
    }
    for (unsigned i = 0; i < image.count && !error; ++i) {
        const LxSegment *s = &image.segment[i];
        uint64_t start = s->address & ~(PAGE - 1),
                 end = (s->address + s->memory_size + PAGE - 1) & ~(PAGE - 1);
        error = map_memory(start, end - start, LX_READ | LX_WRITE);
        if (error) {
            break;
        }
        if (!copy_user(s->address, (void *)(file->data + s->offset), (size_t)s->file_size, 1)) {
            error = -14;
            break;
        }
        for (uint64_t a = start; a < end; a += PAGE) {
            UserPage *p = page_at(a);
            if (!lx_arch_protect(a, s->flags)) {
                error = -12;
                break;
            }
            p->flags = s->flags;
        }
    }
    uint64_t stack = 0;
    if (!error) {
        error = map_memory(STACK_TOP - STACK_BYTES, STACK_BYTES, LX_READ | LX_WRITE);
    }
    if (!error && !build_stack(path, argc, argv, &image, &stack)) {
        error = -7;
    }
    if (error) {
        release_memory();
        selected = 0;
        return error;
    }

    task.path = file->path;
    task.argc = argc;
    size_t offset = 0;
    for (unsigned i = 0; i < argc; ++i) {
        size_t bytes = strlen(argv[i]) + 1;
        task.offsets[i] = (uint16_t)offset;
        memcpy(task.arguments + offset, argv[i], bytes);
        offset += bytes;
    }
    task.entry = image.entry;
    task.stack = stack;
    task.cpu_ticks = 0;
    task.status = 0;
    task.log_head = task.log_size = 0;
    task.priority = 1;
    task.limit = time_limit;
    task.interrupted = 0;
    task.state = LX_READY;
    task.pid = next_pid++;
    task.heap_base = task.heap_end = image.brk;
    task.next_mapping = 0x10000000;
    descriptors[0].type = 1;
    descriptors[1].type = descriptors[2].type = 2;
    descriptors[1].access = descriptors[2].access = 1;
    selected = 0;
    return (int)slot->pid;
}

int lx_spawn(const char *path, unsigned argc, char **argv) { return spawn(path, argc, argv, 0); }

static void pump_foreground_input(void) {
    for (unsigned i = 0; i < sizeof(input_queue) && !task.interrupted; ++i) {
#if defined(MAGNUS_ARM64) || defined(MAGNUS_SERIAL_PORT)
        int key = serial_read();
#else
        int key = accounts_source_allowed(0) ? keyboard_read() : -1;
        if (key < 0 && accounts_source_allowed(1)) {
            key = serial_read();
#ifdef MAGNUS_SSH_CONSOLE
            // Keep gateway markers out of the running program.
            if (key == ACCOUNT_SERIAL_OPEN || key == ACCOUNT_SERIAL_CLOSE) key = 3;
#endif
        }
#endif
        if (key < 0) {
            break;
        }
        accounts_input_activity();
        if (key == 3) {
            task.interrupted = 1;
            break;
        }
        unsigned next = (input_head + 1) & 255u;
        if (next != input_tail) {
            input_queue[input_head] = (uint8_t)key;
            input_head = next;
        }
    }
}

int lx_schedule(void) {
    if (selected) {
        return 0;
    }
    for (unsigned i = 0; i < LX_TASK_SLOTS; ++i) {
        unsigned slot = next_slot;
        next_slot = (next_slot + 1) % LX_TASK_SLOTS;
        if (processes[slot].state != LX_READY) {
            continue;
        }
        select_process(&processes[slot]);
        if (task.foreground) {
            pump_foreground_input();
        }
        int result = 130;
        if (task.limit && task.cpu_ticks >= (uint64_t)task.limit * 100) {
            result = 124;
        } else if (!task.interrupted) {
            task.started = timer_ticks();
            running = 1;
            result = lx_arch_enter(task.entry, task.stack);
            running = 0;
            uint64_t ticks = elapsed();
            task.cpu_ticks += ticks;
            cpu_ticks_total += ticks;
        }
        if (result == LX_SLICE_YIELD && task.limit &&
            task.cpu_ticks >= (uint64_t)task.limit * 100) {
            result = 124;
        }
        uint64_t now = timer_ticks();
        if (task.foreground && (result != LX_SLICE_YIELD || now - task.last_present >= 10)) {
            task.last_present = now;
            present();
        }
        if (result != LX_SLICE_YIELD) {
            finish(result);
        }
        selected = 0;
        return 1;
    }
    return 0;
}

int lx_foreground(unsigned pid) {
    Process *process = find_process(pid);
    if (!process || process->state == LX_EXITED) {
        return -3;
    }
    if (selected || process->state != LX_READY) {
        return -16;
    }
    input_head = input_tail = 0;
    process->foreground = 1;
    process->last_present = timer_ticks();
    while (process->state == LX_READY && !accounts_idle_due()) {
        process_services_poll(1);
        lx_schedule();
    }
    input_head = input_tail = 0;
    if (process->state == LX_READY) {
        process->foreground = 0;
        lx_task_control(pid, LX_TASK_PAUSE, 0);
        return -4;
    }
    return process->status;
}

int lx_run(const char *path, unsigned argc, char **argv) {
    int pid = lx_spawn(path, argc, argv);
    return pid < 0 ? pid : lx_foreground((unsigned)pid);
}

int lx_task_info(unsigned slot, LxTaskInfo *out) {
    if (slot >= LX_TASK_SLOTS || !processes[slot].state || !out) {
        return 0;
    }
    const Process *process = &processes[slot];
    *out = (LxTaskInfo){process->path,         process->cpu_ticks, process->pid,   process->state,
                        process->mapped_pages, process->priority,  process->limit, process->status};
    return 1;
}

uint64_t lx_cpu_ticks_total(void) { return cpu_ticks_total; }

int lx_task_control(unsigned pid, unsigned action, unsigned value) {
    Process *process = find_process(pid);
    if (!process || process->state == LX_EXITED || selected) {
        return 0;
    }
    switch (action) {
    case LX_TASK_PAUSE:
        if (process->state != LX_READY) {
            return 0;
        }
        process->state = LX_PAUSED;
        return 1;
    case LX_TASK_RESUME:
        if (process->state != LX_PAUSED) {
            return 0;
        }
        process->state = LX_READY;
        return 1;
    case LX_TASK_KILL:
        select_process(process);
        finish(137);
        selected = 0;
        return 1;
    case LX_TASK_PRIORITY:
        if (!value || value > 4) {
            return 0;
        }
        process->priority = value;
        return 1;
    case LX_TASK_LIMIT:
        if (value > 3600) {
            return 0;
        }
        process->limit = value;
        return 1;
    default:
        return 0;
    }
}

void lx_session_end(void) {
    // The shell calls this at sign-out when no process is running.
    for (unsigned i = 0; i < LX_TASK_SLOTS; ++i) {
        Process *process = &processes[i];
        if (process->state && process->state != LX_EXITED)
            lx_task_control(process->pid, LX_TASK_KILL, 0);
        memset(process, 0, sizeof(*process));
    }
    memset(input_queue, 0, sizeof(input_queue));
    input_head = input_tail = next_slot = 0;
    time_limit = 10;
}

int lx_restart(unsigned pid) {
    Process *process = find_process(pid);
    if (!process || selected) {
        return -3;
    }
    /* Preserve arguments before recycling the exited process record.
      * */
    char buffer[ARGUMENT_BYTES], *argv[12];
    memcpy(buffer, process->arguments, sizeof(buffer));
    for (unsigned i = 0; i < process->argc; ++i) {
        argv[i] = buffer + process->offsets[i];
    }
    unsigned priority = process->priority, limit = process->limit;
    int replacement = spawn(process->path, process->argc, argv, process->state != LX_EXITED);
    if (replacement < 0) {
        return replacement;
    }
    lx_task_control(pid, LX_TASK_KILL, 0);
    lx_task_control((unsigned)replacement, LX_TASK_PRIORITY, priority);
    lx_task_control((unsigned)replacement, LX_TASK_LIMIT, limit);
    return replacement;
}

int lx_task_log(unsigned pid, void (*emit)(char)) {
    const Process *process = find_process(pid);
    if (!process || !emit) {
        return -3;
    }
    unsigned first = (process->log_head + LOG_BYTES - process->log_size) % LOG_BYTES;
    for (unsigned i = 0; i < process->log_size; ++i) {
        char byte = process->log[(first + i) % LOG_BYTES];
        emit(byte);
    }
    return (int)process->log_size;
}
static FileDescriptor *descriptor(uint64_t fd) {
    return fd < 16 && descriptors[fd].type ? &descriptors[fd] : 0;
}
static int64_t open_file(uint64_t pointer, uint64_t flags) {
    char path[128];
    if (!user_string(pointer, path, sizeof(path))) {
        return -14;
    }
    if (flags & ~(3ull | 0x80000ull | 0x800ull | 0x100ull)) {
        return -22;
    }
    if ((flags & 3) == 3) {
        return -22;
    }
    const InitFile *file = initfs_find(path);
    unsigned type = 0;
    if (!strcmp(path, "/dev/fb0")) {
        if (!task.foreground) {
            return -13;
        }
        DisplayInfo info;
        if (!display_info(&info)) {
            return -19;
        }
        type = 5;
    } else if (!strcmp(path, "/dev/null")) {
        type = 3;
    } else if (!strcmp(path, "/dev/zero")) {
        type = 4;
    } else if (!strcmp(path, "/dev/tty")) {
        type = 6;
    } else if (file) {
        if (flags & 3) {
            return -30;
        }
        if (av_scan_initfs((size_t)(file - init_files), AV_CACHED_READ).verdict != AV_NO_MATCH)
            return -13;
        type = 7;
    }
    if (!type) {
        return -2;
    }
    for (unsigned i = 3; i < 16; ++i) {
        if (!descriptors[i].type) {
            descriptors[i] = (FileDescriptor){file, 0, type, (unsigned)(flags & 3)};
            return i;
        }
    }
    return -24;
}
static int64_t read_file(uint64_t fd, uint64_t address, uint64_t count) {
    FileDescriptor *f = descriptor(fd);
    if (!f) {
        return -9;
    }
    if (f->access == 1) {
        return -9;
    }
    if (count > IO_LIMIT) {
        count = IO_LIMIT;
    }
    if (!check_user(address, (size_t)count, 1)) {
        return -14;
    }
    uint8_t buffer[IO_LIMIT];
    size_t n = 0;
    if (f->type == 7) {
        if (f->offset < f->file->size) {
            n = f->file->size - (size_t)f->offset;
        }
        if (n > count) {
            n = (size_t)count;
        }
        if (n) {
            memcpy(buffer, f->file->data + f->offset, n);
        }
        f->offset += n;
    } else if (f->type == 3) {
        return 0;
    } else if (f->type == 4) {
        n = (size_t)count;
        memset(buffer, 0, n);
    } else if (f->type == 1 || f->type == 6) {
        if (task.foreground && count) {
            pump_foreground_input();
            while (n < count && input_tail != input_head) {
                buffer[n++] = input_queue[input_tail];
                input_tail = (input_tail + 1) & 255u;
            }
        }
        if (!n && count) {
            return -11;
        }
    } else {
        return -9;
    }
    copy_user(address, buffer, n, 1);
    return (int64_t)n;
}
static int64_t write_file(uint64_t fd, uint64_t address, uint64_t count) {
    FileDescriptor *f = descriptor(fd);
    if (!f) {
        return -9;
    }
    if (f->access == 0) {
        return -9;
    }
    if (count > IO_LIMIT) {
        count = IO_LIMIT;
    }
    uint8_t buffer[IO_LIMIT + 1];
    if (!copy_user(address, buffer, (size_t)count, 0)) {
        return -14;
    }
    if (f->type == 3 || f->type == 4) {
        return (int64_t)count;
    }
    if (f->type == 5) {
        DisplayInfo info;
        if (!display_info(&info)) {
            return -19;
        }
        uint64_t size = (uint64_t)info.stride * info.height;
        if (f->offset > size || count > size - f->offset) {
            return -28;
        }
        if (!display_write((size_t)f->offset, buffer, (size_t)count)) {
            return -22;
        }
        f->offset += count;
        return (int64_t)count;
    }
    if (f->type != 2 && f->type != 6) {
        return -9;
    }
    for (size_t i = 0; i < count; ++i) {
        uint8_t byte = buffer[i];
        if ((byte < 32 && byte != '\n' && byte != '\t' && byte != '\r') || byte == 127) {
            byte = '?';
        }
        task.log[task.log_head] = (char)byte;
        task.log_head = (task.log_head + 1) % LOG_BYTES;
        if (task.log_size < LOG_BYTES) {
            ++task.log_size;
        }
        if (task.foreground) {
            console_putc((char)byte);
        }
    }
    return (int64_t)count;
}
typedef struct {
    uint32_t offset, length, msb_right;
} Bitfield;
typedef struct {
    uint32_t xres, yres, xvirtual, yvirtual, xoffset, yoffset, bpp, grayscale;
    Bitfield red, green, blue, transp;
    uint32_t nonstd, activate, height, width, accel, pixclock, left, right, upper, lower, hsync,
        vsync, sync, vmode, rotate, colorspace, reserved[4];
} FbVariable;
typedef struct {
    char id[16];
    uint64_t address;
    uint32_t bytes, type, type_aux, visual;
    uint16_t xpan, ypan, ywrap, padding;
    uint32_t stride;
    uint64_t mmio;
    uint32_t mmio_bytes, accel;
    uint16_t caps, reserved[2], tail;
} FbFixed;
_Static_assert(sizeof(FbVariable) == 160, "Linux fb_var_screeninfo ABI");
_Static_assert(sizeof(FbFixed) == 80, "Linux fb_fix_screeninfo ABI");
static int64_t ioctl_file(uint64_t fd, uint64_t request, uint64_t address) {
    FileDescriptor *f = descriptor(fd);
    if (!f) {
        return -9;
    }
    if (f->type != 5) {
        return -25;
    }
    DisplayInfo info;
    if (!display_info(&info)) {
        return -19;
    }
    if (request == 0x4600) {
        FbVariable v = {0};
        v.xres = v.xvirtual = info.width;
        v.yres = v.yvirtual = info.height;
        v.bpp = 32;
        v.red = (Bitfield){16, 8, 0};
        v.green = (Bitfield){8, 8, 0};
        v.blue = (Bitfield){0, 8, 0};
        v.width = v.height = UINT32_MAX;
        return copy_user(address, &v, sizeof(v), 1) ? 0 : -14;
    }
    if (request == 0x4602) {
        FbFixed v = {0};
        memcpy(v.id, "Magnus software", 15);
        v.bytes = info.stride * info.height;
        v.visual = 2;
        v.stride = info.stride;
        return copy_user(address, &v, sizeof(v), 1) ? 0 : -14;
    }
    if (request == 0x4606 || request == 0x4601) {
        FbVariable v;
        if (!copy_user(address, &v, sizeof(v), 0)) {
            return -14;
        }
        if (v.xoffset || v.yoffset || v.xres != info.width || v.yres != info.height ||
            v.bpp != 32 || v.xvirtual != info.width || v.yvirtual != info.height) {
            return -22;
        }
        present();
        return 0;
    }
    return -25;
}
static int64_t map_request(const uint64_t *a) {
    uint64_t address = a[0], bytes = a[1], prot = a[2], flags = a[3], fd = a[4], offset = a[5];
    if (!bytes || bytes > MAX_PAGES * PAGE || (prot & ~7ull) || (prot & 6) == 6 ||
        (offset & (PAGE - 1)) || (flags & ~0x33ull)) {
        return -22;
    }
    if ((flags & 3) != 1 && (flags & 3) != 2) {
        return -22;
    }
    unsigned permission = 0;
    if (prot & 1) {
        permission |= LX_READ;
    }
    if (prot & 2) {
        permission |= LX_WRITE | LX_READ;
    }
    if (prot & 4) {
        permission |= LX_EXEC | LX_READ;
    }
    if ((permission & (LX_WRITE | LX_EXEC)) == (LX_WRITE | LX_EXEC)) {
        return -13;
    }
    bytes = (bytes + PAGE - 1) & ~(PAGE - 1);
    if (!address) {
        address = task.next_mapping;
    }
    if (address & (PAGE - 1)) {
        return -22;
    }
    FileDescriptor *f = (flags & 0x20) ? 0 : descriptor(fd);
    if (!(flags & 0x20) && (!f || f->type != 5)) {
        return -19;
    }
    DisplayInfo info;
    if (f) {
        if ((prot & 2) && f->access != 2) {
            return -13;
        }
        if (offset || !(flags & 1) || (prot & 4) || task.framebuffer || !display_info(&info)) {
            return -22;
        }
        uint64_t size = (uint64_t)info.stride * info.height;
        if (bytes != ((size + PAGE - 1) & ~(PAGE - 1))) {
            return -22;
        }
    }
    int error = map_memory(address, bytes, permission);
    if (error) {
        return error;
    }
    if (f) {
        task.framebuffer = address;
        task.framebuffer_bytes = (size_t)info.stride * info.height;
    }
    if (!(flags & 0x10)) {
        task.next_mapping = address + bytes + PAGE;
    }
    return (int64_t)address;
}
int64_t lx_syscall(uint64_t number, const uint64_t a[6]) {
    if (!running) {
        return -38;
    }
    switch (number) {
    case 0:
        return read_file(a[0], a[1], a[2]);
    case 1:
        return write_file(a[0], a[1], a[2]);
    case 2:
        return open_file(a[0], a[1]);
    case 3:
        if (!descriptor(a[0])) {
            return -9;
        }
        memset(&descriptors[a[0]], 0, sizeof(descriptors[0]));
        return 0;
    case 5: {
        FileDescriptor *f = descriptor(a[0]);
        if (!f) {
            return -9;
        }
        uint64_t stat[18] = {0};
        stat[1] = a[0] + 1;
        stat[2] = 1;
        stat[3] = (1000ull << 32) | (f->type == 7 ? 0100444 : 0020600);
        stat[4] = 1000;
        stat[6] = f->file ? f->file->size : 0;
        stat[7] = 4096;
        stat[8] = (stat[6] + 511) / 512;
        return copy_user(a[1], stat, sizeof(stat), 1) ? 0 : -14;
    }
    case 8: {
        FileDescriptor *f = descriptor(a[0]);
        if (!f) {
            return -9;
        }
        if (f->type != 5 && f->type != 7) {
            return -29;
        }
        uint64_t size = f->file ? f->file->size : 0;
        DisplayInfo info;
        if (f->type == 5 && display_info(&info)) {
            size = (uint64_t)info.stride * info.height;
        }
        if (a[2] > 2) {
            return -22;
        }
        uint64_t base = a[2] == 1 ? f->offset : a[2] == 2 ? size : 0;
        int64_t delta = (int64_t)a[1];
        if ((delta < 0 && (uint64_t)(-(delta + 1)) + 1 > base) ||
            (delta >= 0 && (uint64_t)delta > INT64_MAX - base)) {
            return -22;
        }
        f->offset = delta < 0 ? base - ((uint64_t)(-(delta + 1)) + 1) : base + (uint64_t)delta;
        return (int64_t)f->offset;
    }
    case 9:
        return map_request(a);
    case 10: {
        if ((a[0] & (PAGE - 1)) || !a[1] || a[1] > MAX_PAGES * PAGE || (a[2] & ~7ull) ||
            (a[2] & 6) == 6) {
            return -22;
        }
        uint64_t bytes = (a[1] + PAGE - 1) & ~(PAGE - 1);
        if (!valid_range(a[0], bytes)) {
            return -22;
        }
        for (uint64_t p = a[0]; p < a[0] + bytes; p += PAGE) {
            if (!page_at(p)) {
                return -12;
            }
        }
        unsigned flags = 0;
        if (a[2] & 1) {
            flags |= LX_READ;
        }
        if (a[2] & 2) {
            flags |= LX_WRITE | LX_READ;
        }
        if (a[2] & 4) {
            flags |= LX_EXEC | LX_READ;
        }
        for (uint64_t p = a[0]; p < a[0] + bytes; p += PAGE) {
            if (!lx_arch_protect(p, flags)) {
                return -12;
            }
            page_at(p)->flags = flags;
        }
        return 0;
    }
    case 11: {
        if ((a[0] & (PAGE - 1)) || !a[1] || a[1] > MAX_PAGES * PAGE) {
            return -22;
        }
        uint64_t bytes = (a[1] + PAGE - 1) & ~(PAGE - 1);
        if (!valid_range(a[0], bytes)) {
            return -22;
        }
        if (task.framebuffer && a[0] < task.framebuffer + task.framebuffer_bytes &&
            task.framebuffer < a[0] + bytes) {
            present();
            task.framebuffer = 0;
        }
        unmap(a[0], bytes);
        return 0;
    }
    case 12: {
        if (!a[0]) {
            return (int64_t)task.heap_end;
        }
        if (a[0] < task.heap_base || a[0] >= 0x8000000) {
            return (int64_t)task.heap_end;
        }
        uint64_t old = (task.heap_end + PAGE - 1) & ~(PAGE - 1),
                 end = (a[0] + PAGE - 1) & ~(PAGE - 1);
        if (end > old && map_memory(old, end - old, LX_READ | LX_WRITE)) {
            return (int64_t)task.heap_end;
        }
        if (end < old) {
            unmap(end, old - end);
        }
        task.heap_end = a[0];
        return (int64_t)a[0];
    }
    case 16:
        return ioctl_file(a[0], a[1], a[2]);
    case 26:
        if (!check_user(a[0], (size_t)a[1], 0)) {
            return -14;
        }
        if ((a[2] & ~7ull) || (a[2] & 5) == 5) {
            return -22;
        }
        present();
        return 0;
    case 39:
        return task.pid;
    case 60:
    case 231:
        lx_stop((int)(a[0] & 255));
    case 63: {
        char names[6][65] = {{0}};
        memcpy(names[0], "Linux", 6);
        memcpy(names[1], "magnus", 7);
        memcpy(names[2], "0.1-magnus-compat", 18);
        memcpy(names[3], "MagnusOS Linux ABI subset", 26);
        memcpy(names[4], "x86_64", 7);
        return copy_user(a[0], names, sizeof(names), 1) ? 0 : -14;
    }
    case 102:
    case 104:
    case 107:
    case 108:
        return 1000;
    case 158:
        if (a[0] == 0x1002 && (!a[1] || check_user(a[1], 1, 0))) {
            return lx_arch_tls(a[1]) ? 0 : -22;
        }
        return -22;
    case 228: {
        if (a[0] != 1) {
            return -22;
        }
        uint64_t ticks = timer_ticks(), time[2] = {ticks / 100, (ticks % 100) * 10000000};
        return copy_user(a[1], time, sizeof(time), 1) ? 0 : -14;
    }
    case 257:
        if (a[0] != (uint64_t)-100) {
            return -9;
        }
        return open_file(a[1], a[2]);
    default:
        return -38;
    }
}
