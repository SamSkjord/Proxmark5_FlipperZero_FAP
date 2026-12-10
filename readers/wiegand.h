#ifndef WIEGAND_H
#define WIEGAND_H

#include <stdbool.h>
#include <stdint.h>

// A decoded Wiegand credential.
typedef struct {
    const char* format; // e.g. "H10301", or "Wiegand" when the length is unknown
    uint32_t fc; // facility / site code (0 when unknown)
    uint32_t cn; // card number (0 when unknown)
    uint8_t bits; // Wiegand bit length, sentinel removed (0 if none found)
    bool known; // true when fc/cn were extracted for a known format
} WiegandCard;

// Decode a plaintext iCLASS credential block (8 bytes, big-endian) that holds a
// Wiegand value with a leading sentinel bit. Known formats (26/34/37-bit) yield
// fc/cn; other lengths return the bit count with known=false.
WiegandCard wiegand_from_block(const uint8_t block[8]);

#endif
