#include "antivirus.h"
#include "accounts.h"
#include "process_manager.h"
#include "i18n.h"
#include "kernel.h"
#include "linux_compat.h"
#include "settings.h"

namespace {
void line(const char *text) {
    console_message(text);
    console_putc('\n');
}

unsigned module(const char *arg) {
    if (!strcmp(arg, "all")) return AV_ALL;
    if (!strcmp(arg, "ramfs")) return AV_RAMFS;
    if (!strcmp(arg, "initfs")) return AV_INITFS;
    if (!strcmp(arg, "exec")) return AV_EXEC;
    return 0;
}

void policy() {
    unsigned mask = av_enabled();
    if (mask == AV_ALL) line("Antivirus is active. RAMFS writes and initfs access are checked.");
    else if (!mask) line("Warning: automatic antivirus checks are OFF.");
    else line("Warning: automatic antivirus checks are partially disabled.");
    console_write("ramfs="); console_write(mask & AV_RAMFS ? "on" : "off");
    console_write("  initfs="); console_write(mask & AV_INITFS ? "on" : "off");
    console_write("  exec="); console_write(mask & AV_EXEC ? "on" : "off");
    console_putc('\n');
    if (mask != AV_ALL) line("Use av on to restore protection. Lock or logout also restores it.");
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

void scan(const char *path) {
    if (!path) {
        for (size_t i = 0; i < init_file_count; ++i)
            report(init_files[i].path, av_scan_initfs(i, AV_FRESH_SCAN));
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
        report(file->path, av_scan_initfs(size_t(file - init_files), AV_FRESH_SCAN));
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
        AvFinding finding = av_scan_initfs(i, AV_FRESH_SCAN);
        if (finding.verdict != AV_NO_MATCH)
            report(init_files[i].path, finding);
    }
}

extern "C" void av_command(unsigned argc, char **argv) {
    if (!accounts_admin()) return;
    const char *op = argc > 1 ? argv[1] : "status";
    if ((argc == 2 || argc == 3) && (!strcmp(op, "on") || !strcmp(op, "off"))) {
        unsigned mask = argc == 2 ? AV_ALL : module(argv[2]);
        if (!mask) { line("av on|off [all|ramfs|initfs|exec]"); return; }
        task_manager_cancel();
        if (!strcmp(op, "off") && (mask & av_enabled())) {
            process_request_av_off(mask);
            return;
        }
        if (!strcmp(op, "on")) av_set_enabled(av_enabled() | mask);
        policy();
    } else if (argc <= 2 && !strcmp(op, "status")) {
        policy();
        console_message("Built-in signatures: ");
        console_uint(antivirus_signature_count + 1, 10);
        console_message("\nScanned / rejected: ");
        AvStats stats = av_stats();
        console_uint(stats.scanned, 10);
        console_putc('/');
        console_uint(stats.rejected, 10);
        console_message("\nSignature / integrity / invalid: ");
        console_uint(stats.signatures, 10);
        console_putc('/');
        console_uint(stats.integrity, 10);
        console_putc('/');
        console_uint(stats.invalid, 10);
        console_message("\nSHA-256 calls / hashed bytes: ");
        console_uint(stats.hashes, 10);
        console_putc('/');
        console_uint(stats.hashed_bytes, 10);
        console_message("\nReused read-only initfs checks: ");
        console_uint(stats.initfs_cache_hits, 10);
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
        line(av_self_test() ? "Antivirus self-test passed." : "Antivirus self-test failed.");
    } else {
        line("av status | av scan [file] | av log | av test");
        line("av on|off [all|ramfs|initfs|exec]");
    }
}
