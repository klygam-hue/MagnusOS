#include "antivirus.h"
#include "kernel.h"
#include "sha256.h"

enum { event_count = 16, max_scan_bytes = 8 * 1024 * 1024 };
static AvEvent events[event_count];
static unsigned event_next;
static AvStats stats;

static int eicar_padding(const uint8_t *data, size_t size) {
    for (size_t i = 68; i < size; ++i) {
        uint8_t c = data[i];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != 0x1a)
            return 0;
    }
    return 1;
}

static AvFinding inspect(const uint8_t *data, size_t size, const uint8_t *expected) {
    if ((!data && size) || size > max_scan_bytes)
        return (AvFinding){AV_INPUT, NULL};
    uint8_t digest[32];
    sha256_bytes(data, size, digest);
    if (size >= 68 && size <= 128 && !memcmp(data, "X5O!", 4) && eicar_padding(data, size)) {
        uint8_t prefix[32];
        const uint8_t *eicar = digest;
        if (size != 68) {
            sha256_bytes(data, 68, prefix);
            eicar = prefix;
        }
        if (!memcmp(eicar, antivirus_eicar_sha256, sizeof(digest)))
            return (AvFinding){AV_SIGNATURE, "EICAR-AV-Test"};
    }
    for (size_t i = 0; i < antivirus_signature_count; ++i) {
        const AvSignature *signature = &antivirus_signatures[i];
        if (!memcmp(digest, signature->sha256, sizeof(digest)))
            return (AvFinding){AV_SIGNATURE, signature->name};
    }
    if (expected && memcmp(digest, expected, sizeof(digest)))
        return (AvFinding){AV_INTEGRITY, NULL};
    return (AvFinding){AV_NO_MATCH, NULL};
}

AvFinding av_scan(const char *name, const void *data, size_t size, const uint8_t *expected) {
    AvFinding result = inspect(data, size, expected);
    ++stats.scanned;
    if (result.verdict != AV_NO_MATCH) {
        AvEvent *event = &events[event_next++ % event_count];
        event->finding = result;
        size_t i = 0;
        if (name) {
            for (; i + 1 < sizeof(event->name) && name[i]; ++i) {
                unsigned char c = (unsigned char)name[i];
                event->name[i] = c >= 32 && c < 127 ? (char)c : '?';
            }
        }
        event->name[i] = 0;
        ++stats.rejected;
    }
    return result;
}

AvStats av_stats(void) { return stats; }

int av_event(unsigned newest_first, AvEvent *out) {
    if (!out || newest_first >= event_count || newest_first >= event_next)
        return 0;
    *out = events[(event_next - 1 - newest_first) % event_count];
    return 1;
}

void av_session_end(void) {
    memset(events, 0, sizeof(events));
    event_next = 0;
}
