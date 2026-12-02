#include "display.h"
#include "antivirus.h"
#include "i18n.h"
#include "kernel.h"
#include "linux_compat.h"
extern "C" void linux_command(unsigned argc, char **argv) {
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "help"))) {
        console_message(
            "linux status | linux files | linux inspect /bin/file | linux run /bin/file [args]\n");
        console_message("Static ELF64 programs use a limited Linux syscall ABI.\n");
        console_message("linux limit [0..3600] (0 disables the timer limit)\n");
        console_message("Use proc start /bin/file [args] to run in the background.\n");
        return;
    }
    if (argc == 2 && !strcmp(argv[1], "files")) {
        for (size_t i = 0; i < init_file_count; ++i) {
            console_write(init_files[i].path);
            console_write("  ");
            console_uint(init_files[i].size, 10);
            console_message(" bytes\n");
        }
        return;
    }
    if (argc == 2 && !strcmp(argv[1], "status")) {
        if (lx_arch_supported()) {
            console_message("Linux ABI: x86_64 static ELF, ring 3, syscall, W^X\n");
        } else {
            console_message("Linux ABI: ELF inspection and initfs are available; ARM64 execution "
                            "is pending.\n");
        }
        DisplayInfo info;
        if (display_info(&info)) {
            console_message("Linux graphics: /dev/fb0 software XRGB8888, mmap/write/ioctl/msync\n");
        } else {
            console_message("Linux graphics: no active framebuffer; check BIOS VBE support.\n");
        }
        console_message(
            "Xorg/Wayland/Mesa require more Linux APIs: DRM/KMS, evdev, IPC and processes.\n");
        return;
    }
    if ((argc == 2 || argc == 3) && !strcmp(argv[1], "limit")) {
        if (argc == 3) {
            unsigned value = 0;
            size_t size = strlen(argv[2]);
            bool valid = size > 0 && size <= 4;
            for (size_t i = 0; i < size && valid; ++i) {
                valid = argv[2][i] >= '0' && argv[2][i] <= '9';
                if (valid) {
                    value = value * 10 + unsigned(argv[2][i] - '0');
                }
            }
            if (!valid || !lx_set_time_limit(value)) {
                console_message("usage: linux limit 0..3600\n");
                return;
            }
        }
        console_message("Default CPU limit for new processes (0=disabled): ");
        console_uint(lx_time_limit(), 10);
        console_putc('\n');
        return;
    }
    if (argc == 3 && !strcmp(argv[1], "inspect")) {
        const InitFile *file = initfs_find(argv[2]);
        if (!file) {
            console_message("error: file not found\n");
            return;
        }
        if (av_scan(file->path, file->data, file->size, file->sha256).verdict != AV_NO_MATCH) {
            console_message("Antivirus denied file access. See av log.\n");
            return;
        }
        LxImage image;
        int error = lx_elf_inspect(file->data, file->size, 0, &image);
        if (error) {
            console_message("ELF rejected, errno: ");
            console_uint(unsigned(-error), 10);
            console_putc('\n');
            return;
        }
        console_message("ELF machine: ");
        console_uint(image.machine, 10);
        console_message(" entry=0x");
        console_uint(image.entry, 16);
        console_message(" load segments: ");
        console_uint(image.count, 10);
        console_putc('\n');
        return;
    }
    if (argc >= 3 && !strcmp(argv[1], "run")) {
        int result = lx_run(argv[2], argc - 2, argv + 2);
        if (result < 0) {
            console_message("Linux launch failed, errno: ");
            console_uint(unsigned(-result), 10);
        } else {
            console_message("Linux exit status: ");
            console_uint(unsigned(result), 10);
        }
        console_putc('\n');
        return;
    }
    console_message("usage: linux help\n");
}
