#ifndef MAGNUS_SHA256_H
#define MAGNUS_SHA256_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void sha256_bytes(const void *data, size_t bytes, uint8_t digest[32]);
void sha256_password(const char *password, size_t bytes, const uint8_t salt[16],
                     unsigned rounds, uint8_t result[32]);
void secure_erase(void *data, size_t bytes);
#ifdef __cplusplus
}
#endif
#endif
