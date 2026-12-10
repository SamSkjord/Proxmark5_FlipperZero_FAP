#ifndef DES_H
#define DES_H

#include <stdbool.h>
#include <stdint.h>

// Minimal DES / 2-key 3DES in ECB, one 8-byte block at a time. Bundled because
// the Flipper SDK does not export mbedtls' DES to apps. Used only to decrypt an
// iCLASS transport-encrypted credential block with a key the user supplies.

// Encrypt (decrypt=false) or decrypt (decrypt=true) one block with single DES.
void des_ecb(const uint8_t key[8], const uint8_t in[8], uint8_t out[8], bool decrypt);

// 2-key 3DES (EDE) on one block. key is K1||K2 (16 bytes); the cipher uses
// K1,K2,K1, matching mbedtls_des3_set2key_*.
void des3_2key_ecb(const uint8_t key[16], const uint8_t in[8], uint8_t out[8], bool decrypt);

#endif
