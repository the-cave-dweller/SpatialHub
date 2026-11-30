/* SHA3-256 + HMAC-SHA3-256 (through OpenSSL libcrypto).
   Used for the SR+AUTH challenge/response of the Dimenco lens board. */
#ifndef ODYSSEY_SHA3_H
#define ODYSSEY_SHA3_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* out: 32 bytes */
void sha3_256(const void *data, size_t len, uint8_t out[32]);

/* Arbitrary key (hashed internally if it is >136 bytes). out: 32 bytes */
void hmac_sha3_256(const void *key, size_t klen, const void *msg, size_t mlen, uint8_t out[32]);

#ifdef __cplusplus
}
#endif
#endif
