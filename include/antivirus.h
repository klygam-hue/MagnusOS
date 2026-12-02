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
typedef struct { uint64_t scanned, rejected; } AvStats;
typedef struct { AvFinding finding; char name[128]; } AvEvent;
extern const AvSignature antivirus_signatures[];
extern const size_t antivirus_signature_count;
extern const uint8_t antivirus_eicar_sha256[32];

/* expected — доверенный хеш из образа ядра, если он предусмотрен источником. */
AvFinding av_scan(const char *name, const void *data, size_t size, const uint8_t *expected);
AvStats av_stats(void);
int av_event(unsigned newest_first, AvEvent *out);
void av_session_end(void);
void av_boot_scan(void);
void av_command(unsigned argc, char **argv);

#ifdef __cplusplus
}
#endif
#endif
