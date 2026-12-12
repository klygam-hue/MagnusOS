#include "antivirus.h"
#include "kernel.h"
#include "linux_compat.h"
#include "sha256.h"

enum { event_count = 16, max_scan_bytes = 8 * 1024 * 1024 };
static AvEvent events[event_count];
static unsigned event_next, event_used;
static AvStats stats;
/* Cache successful checks for read-only initfs files, one bit per file. */
static uint64_t verified_initfs;
static unsigned enabled = AV_ALL;

unsigned av_enabled(void) { return enabled; }

void av_set_enabled(unsigned mask) {
    if (mask > AV_ALL || mask == enabled) return;
    /* Discard cached trust whenever scan policy changes. */
    verified_initfs = 0;
    enabled = mask;
}

static int eicar_padding(const uint8_t *data, size_t size) {
    for (size_t i = 68; i < size; ++i) {
        uint8_t c = data[i];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != 0x1a)
            return 0;
    }
    return 1;
}

static void hash(const void *data, size_t size, uint8_t digest[32], AvStats *counts) {
    sha256_bytes(data, size, digest);
    if (counts) {
        ++counts->hashes;
        counts->hashed_bytes += size;
    }
}

static const char *lookup(const uint8_t digest[32]) {
    size_t first = 0, end = antivirus_signature_count;
    while (first < end) {
        size_t mid = first + (end - first) / 2;
        const AvSignature *entry = &antivirus_signatures[mid];
        int cmp = memcmp(digest, entry->sha256, sizeof(entry->sha256));
        if (!cmp) return entry->name;
        if (cmp < 0) end = mid;
        else first = mid + 1;
    }
    return NULL;
}

static AvFinding inspect(const uint8_t *data, size_t size, const uint8_t *expected, AvStats *counts) {
    if ((!data && size) || size > max_scan_bytes)
        return (AvFinding){AV_INPUT, NULL};
    uint8_t digest[32];
    int hashed = 0;
    if (size >= 68 && size <= 128 && !memcmp(data, "X5O!", 4) && eicar_padding(data, size)) {
        hash(data, 68, digest, counts);
        hashed = size == 68;
        if (!memcmp(digest, antivirus_eicar_sha256, sizeof(digest)))
            return (AvFinding){AV_SIGNATURE, "EICAR-AV-Test"};
    }
    if (expected || antivirus_signature_count) {
        if (!hashed) hash(data, size, digest, counts);
        const char *signature = lookup(digest);
        if (signature) return (AvFinding){AV_SIGNATURE, signature};
        if (expected && memcmp(digest, expected, sizeof(digest)))
            return (AvFinding){AV_INTEGRITY, NULL};
    }
    return (AvFinding){AV_NO_MATCH, NULL};
}

static AvFinding record(const char *name, AvFinding result) {
    ++stats.scanned;
    if (result.verdict != AV_NO_MATCH) {
        ++stats.rejected;
        if (result.verdict == AV_SIGNATURE) ++stats.signatures;
        else if (result.verdict == AV_INTEGRITY) ++stats.integrity;
        else ++stats.invalid;
        AvEvent *event = &events[event_next];
        event_next = (event_next + 1) % event_count;
        if (event_used < event_count) ++event_used;
        *event = (AvEvent){0};
        event->finding = result;
        if (name) {
            for (size_t i = 0; i + 1 < sizeof(event->name) && name[i]; ++i) {
                unsigned char c = (unsigned char)name[i];
                event->name[i] = c >= 32 && c < 127 ? (char)c : '?';
            }
        }
    }
    return result;
}

AvFinding av_scan(const char *name, const void *data, size_t size, const uint8_t *expected) {
    return record(name, inspect(data, size, expected, &stats));
}

AvFinding av_scan_initfs(size_t index, AvInitfsMode mode) {
    if (index >= init_file_count || (unsigned)mode > AV_LAUNCH)
        return record(NULL, (AvFinding){AV_INPUT, NULL});
    if ((mode == AV_CACHED_READ && !(enabled & AV_INITFS)) ||
        (mode == AV_LAUNCH && !(enabled & AV_EXEC)))
        return (AvFinding){AV_NO_MATCH, NULL};
    uint64_t bit = index < 64 ? UINT64_C(1) << index : 0;
    if (mode == AV_CACHED_READ && (verified_initfs & bit)) {
        ++stats.scanned;
        ++stats.initfs_cache_hits;
        return (AvFinding){AV_NO_MATCH, NULL};
    }
    const InitFile *file = &init_files[index];
    AvFinding finding = av_scan(file->path, file->data, file->size, file->sha256);
    if (finding.verdict == AV_NO_MATCH) verified_initfs |= bit;
    else verified_initfs &= ~bit;
    return finding;
}

int av_self_test(void) {
    uint8_t sample[69];
    for (size_t i = 0; i < sizeof(antivirus_eicar_sample); ++i)
        sample[i] = antivirus_eicar_sample[i] ^ 0xa5;
    sample[68] = '\n';
    AvFinding hit = inspect(sample, sizeof(sample), NULL, NULL);
    sample[68] = '!';
    AvFinding miss = inspect(sample, sizeof(sample), NULL, NULL);
    return hit.verdict == AV_SIGNATURE && !strcmp(hit.signature, "EICAR-AV-Test") &&
           miss.verdict == AV_NO_MATCH;
}

AvStats av_stats(void) { return stats; }

int av_event(unsigned newest_first, AvEvent *out) {
    if (!out || newest_first >= event_used)
        return 0;
    *out = events[(event_next + event_count - 1 - newest_first) % event_count];
    return 1;
}

void av_session_end(void) {
    av_set_enabled(AV_ALL);
    memset(events, 0, sizeof(events));
    event_next = event_used = 0;
}
