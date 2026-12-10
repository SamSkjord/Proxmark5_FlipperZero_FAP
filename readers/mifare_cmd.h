#ifndef MIFARE_CMD_H
#define MIFARE_CMD_H

// MIFARE Classic command structures, copied from the Proxmark3 firmware
// (include/mifare.h / pm3_cmd.h) so CMD_HF_MIFARE_READBL matches the PM5
// firmware byte for byte. The vendored pm3_cmd.h does not carry them.

#include "pm3_cmd.h" // PACKED

// CMD_HF_MIFARE_READBL request: one block, keytype 0 = key A, 1 = key B.
typedef struct {
    uint8_t blockno;
    uint8_t keytype;
    uint8_t key[6];
} PACKED mf_readblock_t;

#endif
