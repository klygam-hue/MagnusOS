#include "sha256.h"
#include "kernel.h"

static const uint32_t constants[] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

static uint32_t rotate(uint32_t value, unsigned bits) {
    return (value >> bits) | (value << (32 - bits));
}

static void compress(uint32_t *state, const uint8_t *block) {
    uint32_t words[64];
    for (unsigned i = 0; i < 16; ++i) {
        const uint8_t *p = block + i * 4;
        words[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    }
    for (unsigned i = 16; i < 64; ++i) {
        uint32_t x = words[i - 15], y = words[i - 2];
        words[i] = words[i - 16] + (rotate(x, 7) ^ rotate(x, 18) ^ (x >> 3)) +
                   words[i - 7] + (rotate(y, 17) ^ rotate(y, 19) ^ (y >> 10));
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (unsigned i = 0; i < 64; ++i) {
        uint32_t choose = (e & f) ^ (~e & g), majority = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t1 = h + (rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)) + choose + constants[i] + words[i];
        uint32_t t2 = (rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)) + majority;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    uint32_t result[] = {a, b, c, d, e, f, g, h};
    for (unsigned i = 0; i < 8; ++i)
        state[i] += result[i];
}

static const uint32_t initial[] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

static void digest_state(const uint32_t state[8], uint8_t digest[32]) {
    for (unsigned i = 0; i < 32; ++i)
        digest[i] = (uint8_t)(state[i / 4] >> (24 - (i % 4) * 8));
}

void sha256_bytes(const void *data, size_t bytes, uint8_t digest[32]) {
    const uint8_t *input = data;
    uint32_t state[8];
    memcpy(state, initial, sizeof(state));
    uint64_t length = (uint64_t)bytes * 8;
    while (bytes >= 64) {
        compress(state, input);
        input += 64;
        bytes -= 64;
    }
    uint8_t tail[128] = {0};
    if (bytes) memcpy(tail, input, bytes);
    tail[bytes] = 0x80;
    unsigned end = bytes < 56 ? 64 : 128;
    for (unsigned i = 0; i < 8; ++i)
        tail[end - i - 1] = (uint8_t)(length >> (8 * i));
    compress(state, tail);
    if (end == 128)
        compress(state, tail + 64);
    digest_state(state, digest);
}

void secure_erase(void *data, size_t bytes) {
    volatile uint8_t *p = data;
    while (bytes--) *p++ = 0;
}

/* HMAC with precomputed ipad/opad states. All messages here are shorter than 56 bytes. */
static void hmac_tail(const uint32_t prefix[8], const uint8_t *data, unsigned length, uint8_t out[32]) {
    uint8_t block[64] = {0};
    uint32_t state[8];
    memcpy(block, data, length);
    block[length] = 0x80;
    unsigned bits = (64 + length) * 8;
    block[62] = (uint8_t)(bits >> 8);
    block[63] = (uint8_t)bits;
    memcpy(state, prefix, sizeof(state));
    compress(state, block);
    digest_state(state, out);
}

void sha256_password(const char *password, size_t bytes, const uint8_t salt[16],
                     unsigned rounds, uint8_t result[32]) {
    uint8_t key[64] = {0}, block[64], value[32], first[20] = {0};
    uint32_t inner[8], outer[8];
    if (bytes > sizeof(key)) sha256_bytes(password, bytes, key);
    else memcpy(key, password, bytes);
    memcpy(inner, initial, sizeof(inner));
    memcpy(outer, initial, sizeof(outer));
    for (unsigned i = 0; i < sizeof(key); ++i) block[i] = key[i] ^ 0x36;
    compress(inner, block);
    for (unsigned i = 0; i < sizeof(key); ++i) block[i] = key[i] ^ 0x5c;
    compress(outer, block);
    memcpy(first, salt, 16);
    first[19] = 1;
    hmac_tail(inner, first, sizeof(first), value);
    hmac_tail(outer, value, sizeof(value), value);
    memcpy(result, value, sizeof(value));
    for (unsigned i = 1; i < rounds; ++i) {
        hmac_tail(inner, value, sizeof(value), value);
        hmac_tail(outer, value, sizeof(value), value);
        for (unsigned j = 0; j < sizeof(value); ++j) result[j] ^= value[j];
    }
    secure_erase(key, sizeof(key));
    secure_erase(block, sizeof(block));
    secure_erase(value, sizeof(value));
    secure_erase(inner, sizeof(inner));
    secure_erase(outer, sizeof(outer));
}
