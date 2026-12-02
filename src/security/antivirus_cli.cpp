#include "antivirus.h"
#include "i18n.h"
#include "kernel.h"
#include "linux_compat.h"
#include "settings.h"

namespace {
void line(const char *text) {
    console_message(text);
    console_putc('\n');
}

void report(const char *path, AvFinding finding) {
    console_write(path);
    console_write("  ");
    switch (finding.verdict) {
    case AV_SIGNATURE:
        console_message("Blocked signature: ");
        console_write(finding.signature);
        console_putc('\n');
        break;
    case AV_INTEGRITY:
        line("Integrity check failed");
        break;
    case AV_INPUT:
        line("File exceeds scanner limits or is invalid");
        break;
    default:
        line("No matching signature");
        break;
    }
}

AvFinding scan_initfs(const InitFile &file) {
    return av_scan(file.path, file.data, file.size, file.sha256);
}

void scan(const char *path) {
    if (!path) {
        for (size_t i = 0; i < init_file_count; ++i)
            report(init_files[i].path, scan_initfs(init_files[i]));
        for (unsigned i = 0; i < shell_file_capacity(); ++i) {
            const char *name;
            const void *data;
            size_t bytes;
            if (shell_file_at(i, &name, &data, &bytes))
                report(name, av_scan(name, data, bytes, nullptr));
        }
        return;
    }
    if (const auto *file = initfs_find(path)) {
        report(file->path, scan_initfs(*file));
        return;
    }
    const void *data;
    size_t bytes;
    if (shell_read_file(path, &data, &bytes))
        report(path, av_scan(path, data, bytes, nullptr));
    else
        line("error: file not found");
}
} // namespace

extern "C" void av_boot_scan(void) {
    for (size_t i = 0; i < init_file_count; ++i) {
        AvFinding finding = scan_initfs(init_files[i]);
        if (finding.verdict != AV_NO_MATCH)
            report(init_files[i].path, finding);
    }
}

extern "C" void av_command(unsigned argc, char **argv) {
    const char *op = argc > 1 ? argv[1] : "status";
    if (argc <= 2 && !strcmp(op, "status")) {
        line("Antivirus is active. RAMFS writes and initfs access are checked.");
        console_message("Built-in signatures: ");
        console_uint(antivirus_signature_count + 1, 10);
        console_message("\nScanned / rejected: ");
        AvStats stats = av_stats();
        console_uint(stats.scanned, 10);
        console_putc('/');
        console_uint(stats.rejected, 10);
        console_putc('\n');
    } else if (argc <= 3 && !strcmp(op, "scan")) {
        scan(argc == 3 ? argv[2] : nullptr);
    } else if (argc == 2 && !strcmp(op, "log")) {
        AvEvent event;
        if (!av_event(0, &event))
            line("No antivirus events in this session.");
        for (unsigned i = 0; av_event(i, &event); ++i)
            report(event.name, event.finding);
    } else if (argc == 2 && !strcmp(op, "test")) {
        constexpr char sample[] = "MagnusOS antivirus self-test record v1";
        AvFinding finding = av_scan("av-self-test", sample, sizeof(sample) - 1, nullptr);
        line(finding.verdict == AV_SIGNATURE ? "Antivirus self-test passed." : "Antivirus self-test failed.");
    } else {
        line("av status | av scan [file] | av log | av test");
    }
}
