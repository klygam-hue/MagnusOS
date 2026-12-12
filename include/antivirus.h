#ifndef MAGNUS_ANTIVIRUS_H
#define MAGNUS_ANTIVIRUS_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum { AV_NO_MATCH, AV_SIGNATURE, AV_INTEGRITY, AV_INPUT } AvVerdict;
typedef struct { AvVerdict verdict; const char *signature; } AvFinding;
typedef struct { const char *name; uint8_t sha256[32]; } AvSignature;
typedef struct {
    uint64_t scanned, rejected, signatures, integrity, invalid;
    uint64_t hashes, hashed_bytes, initfs_cache_hits;
} AvStats;
typedef struct { AvFinding finding; char name[128]; } AvEvent;
extern const AvSignature antivirus_signatures[];
extern const size_t antivirus_signature_count;
extern const uint8_t antivirus_eicar_sha256[32];
extern const uint8_t antivirus_eicar_sample[68];

/* expected is the trusted digest from the kernel image, when available. */
AvFinding av_scan(const char *name, const void *data, size_t size, const uint8_t *expected);
/* Automatic scan policy applies until lock or sign-out. */
enum { AV_RAMFS = 1, AV_INITFS = 2, AV_EXEC = 4, AV_ALL = 7 };
unsigned av_enabled(void);
void av_set_enabled(unsigned mask);
typedef enum { AV_CACHED_READ, AV_FRESH_SCAN, AV_LAUNCH } AvInitfsMode;
AvFinding av_scan_initfs(size_t index, AvInitfsMode mode);
int av_self_test(void);
AvStats av_stats(void);
int av_event(unsigned newest_first, AvEvent *out);
void av_session_end(void);
void av_boot_scan(void);
void av_command(unsigned argc, char **argv);

#ifdef __cplusplus
}
#endif
#endif
