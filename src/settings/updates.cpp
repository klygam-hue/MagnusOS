#include "updates.h"
#include "i18n.h"
#include "kernel.h"
#include "linux_compat.h"
#include "serial_transfer.h"
#if !defined(MAGNUS_ARM64) && !defined(MAGNUS_SERIAL_PORT)
#include "net.h"
#endif

namespace {
constexpr unsigned header_bytes = 8, record_bytes = 168, path_offset = 40;
// Legacy MUC1 catalogs can contain type 2 records. The table skips them.
constexpr unsigned legacy_record_kind = 2;
static_assert(UPDATE_CATALOG_SIZE == header_bytes + UPDATE_MAX_ROWS * record_bytes);
#if defined(MAGNUS_SERIAL_PORT)
constexpr unsigned architecture = MAGNUS_SERIAL_PORT;
#elif defined(MAGNUS_ARM64)
constexpr unsigned architecture = 2;
#else
constexpr unsigned architecture = 1;
uint32_t server;
#endif
uint8_t catalogs[2][UPDATE_CATALOG_SIZE];
unsigned active_catalog, count;

unsigned word(const uint8_t *p) { return unsigned(p[0]) | unsigned(p[1]) << 8; }
ReleaseVersion record_version(const uint8_t *p) {
    return {uint16_t(word(p + 2)), uint16_t(word(p + 4)), uint16_t(word(p + 6))};
}
const uint8_t *record(const uint8_t *data, unsigned i) {
    return data + header_bytes + i * record_bytes;
}
const char *path_of(const uint8_t *p) { return reinterpret_cast<const char *>(p + path_offset); }

bool valid_catalog(const uint8_t *data) {
    unsigned entries = word(data + 6);
    if (memcmp(data, "MUC1", 4) || data[4] != architecture || data[5] ||
        !entries || entries > UPDATE_MAX_ROWS)
        return false;
    bool has_os = false;
    for (unsigned i = 0; i < entries; ++i) {
        const auto *p = record(data, i);
        unsigned kind = p[0];
        if ((kind != UPDATE_OS && kind != UPDATE_APP && kind != legacy_record_kind) || p[1])
            return false;
        const char *path = path_of(p);
        unsigned n = 0;
        while (n < 128 && path[n]) {
            if (path[n] < 33 || path[n] > 126)
                return false;
            ++n;
        }
        if (n == 128 || (kind == UPDATE_APP ? n < 2 || path[0] != '/' : n != 0))
            return false;
        if (kind != UPDATE_APP) {
            if (!updates_version_known(record_version(p)))
                return false;
            if (kind == UPDATE_OS) has_os = true;
        }
        for (unsigned j = 0; j < i; ++j) {
            const auto *other = record(data, j);
            if (other[0] == kind && !strcmp(path, path_of(other)))
                return false;
        }
    }
    return has_os;
}

UpdateConnection activate(unsigned staging) {
    if (!valid_catalog(catalogs[staging]))
        return UPDATE_INVALID;
    active_catalog = staging;
    count = word(catalogs[staging] + 6);
    return UPDATE_READY;
}

int compare(ReleaseVersion a, ReleaseVersion b) {
    if (a.major != b.major) return int(a.major) - int(b.major);
    if (a.minor != b.minor) return int(a.minor) - int(b.minor);
    return int(a.patch) - int(b.patch);
}

UpdateRow row(UpdateKind kind, const char *path, ReleaseVersion version, const uint8_t *digest) {
    UpdateRow result{kind, path, version, {}, UPDATE_NO_ENTRY};
    for (unsigned i = 0; i < count; ++i) {
        const auto *p = record(catalogs[active_catalog], i);
        if (p[0] != kind || (kind == UPDATE_APP && strcmp(path, path_of(p))))
            continue;
        result.available = record_version(p);
        bool other = digest && memcmp(digest, p + 8, 32);
        if (updates_version_known(version) && updates_version_known(result.available)) {
            int order = compare(version, result.available);
            result.status = order < 0 ? UPDATE_NEWER : order > 0 ? UPDATE_LOCAL_NEWER
                                           : other ? UPDATE_OTHER_BUILD : UPDATE_CURRENT;
        } else {
            result.status = other ? UPDATE_UNVERSIONED : UPDATE_CURRENT;
        }
        break;
    }
    return result;
}

void line(const char *s) { console_message(s); console_putc('\n'); }

void print_table() {
    UpdateRow rows[UPDATE_MAX_ROWS];
    unsigned used = updates_report(rows);
    const char *status[] = {"No catalog entry", "Current", "Update available", "Local version is newer",
                            "Different build of the same version", "Different file; version unavailable"};
    for (unsigned i = 0; i < used; ++i) {
        const auto &entry = rows[i];
        console_write(entry.path);
        console_write("  ");
        char current[18], available[18];
        updates_format_version(entry.installed, current);
        updates_format_version(entry.available, available);
        console_write(current);
        console_write(" -> ");
        console_write(available);
        console_write("  ");
        console_message(status[entry.status]);
        console_putc('\n');
    }
}
} // namespace

extern "C" int updates_version_known(ReleaseVersion value) {
    return value.major || value.minor || value.patch;
}

extern "C" void updates_format_version(ReleaseVersion value, char out[18]) {
    if (!updates_version_known(value)) {
        out[0] = '-'; out[1] = 0;
        return;
    }
    unsigned fields[] = {value.major, value.minor, value.patch};
    unsigned pos = 0;
    for (unsigned i = 0; i < 3; ++i) {
        if (i) out[pos++] = '.';
        char digits[5];
        unsigned n = 0, number = fields[i];
        do { digits[n++] = char('0' + number % 10); number /= 10; } while (number);
        while (n) out[pos++] = digits[--n];
    }
    out[pos] = 0;
}

extern "C" int updates_loaded(void) { return count != 0; }

extern "C" unsigned updates_report(UpdateRow rows[UPDATE_MAX_ROWS]) {
    unsigned used = 0;
    rows[used++] = row(UPDATE_OS, "MagnusOS", magnus_os_version, nullptr);
    for (size_t i = 0; i < init_file_count && used < UPDATE_MAX_ROWS; ++i) {
        const auto &file = init_files[i];
        if (file.size >= 4 && !memcmp(file.data, "\177ELF", 4))
            rows[used++] = row(UPDATE_APP, file.path, file.version, file.sha256);
    }
    return used;
}

extern "C" UpdateConnection updates_refresh(void) {
#if !defined(MAGNUS_ARM64) && !defined(MAGNUS_SERIAL_PORT)
    if (server) {
        unsigned staging = 1 - active_catalog;
        if (!network_fetch_update_catalog(server, catalogs[staging], sizeof(catalogs[staging])))
            return UPDATE_OFFLINE;
        return activate(staging);
    }
#endif
    return updates_loaded() ? UPDATE_READY : UPDATE_NO_SOURCE;
}

extern "C" void updates_command(unsigned argc, char **argv) {
    if (argc < 2 || argc > 3 || strcmp(argv[1], "updates")) {
        line("usage: check updates [IPv4|serial]");
        return;
    }
    UpdateConnection connection;
    if (argc == 3 && !strcmp(argv[2], "serial")) {
        unsigned staging = 1 - active_catalog;
        connection = serial_receive_blob(catalogs[staging], sizeof(catalogs[staging]), "MUC READY\n", "MUC1")
                         ? activate(staging) : UPDATE_OFFLINE;
        serial_transfer_marker(connection == UPDATE_READY ? "MUC OK\n" : "MUC FAIL\n");
#if !defined(MAGNUS_ARM64) && !defined(MAGNUS_SERIAL_PORT)
        if (connection == UPDATE_READY) server = 0;
#endif
    } else {
        if (argc == 3) {
#if !defined(MAGNUS_ARM64) && !defined(MAGNUS_SERIAL_PORT)
            uint32_t address;
            if (!net_parse_ip(argv[2], &address) || !address) {
                line("Update source must be a LAN IPv4 address or serial.");
                return;
            }
            server = address;
#else
            line("Use check updates serial on this platform.");
            return;
#endif
        }
        connection = updates_refresh();
    }
    if (connection == UPDATE_NO_SOURCE)
        line("No update catalog. Set a source with check updates IPv4 or send a catalog over serial.");
    else if (connection == UPDATE_OFFLINE)
        line("Update source unavailable.");
    else if (connection == UPDATE_INVALID)
        line("Invalid update catalog or wrong architecture.");
    if (updates_loaded()) {
        if (connection != UPDATE_READY) line("Showing the previous catalog.");
        line("Catalog results are informational; installation is manual.");
    }
    print_table();
}
