#include "wiegand.h"

// The credential block stores the Wiegand bitstream right-justified, preceded by
// a single "1" sentinel bit that marks its length. Strip the sentinel, then read
// the facility code and card number by the field layout of the matching format.
WiegandCard wiegand_from_block(const uint8_t block[8]) {
    WiegandCard card = {.format = "Wiegand"};

    uint64_t v = 0;
    for(int i = 0; i < 8; i++)
        v = (v << 8) | block[i];
    if(v == 0) return card;

    // The sentinel is the most significant set bit; the bits below it are the
    // Wiegand value.
    int top = 63;
    while(top > 0 && ((v >> top) & 1ULL) == 0)
        top--;
    card.bits = (uint8_t)top;
    uint64_t w = v & ((top >= 64) ? ~0ULL : ((1ULL << top) - 1ULL));

    // Each format is: leading parity, facility, card number, trailing parity.
    switch(card.bits) {
    case 26: // HID H10301: 8-bit FC, 16-bit CN
        card.format = "H10301";
        card.fc = (uint32_t)((w >> 17) & 0xFF);
        card.cn = (uint32_t)((w >> 1) & 0xFFFF);
        card.known = true;
        break;
    case 34: // HID H10306: 16-bit FC, 16-bit CN
        card.format = "H10306";
        card.fc = (uint32_t)((w >> 17) & 0xFFFF);
        card.cn = (uint32_t)((w >> 1) & 0xFFFF);
        card.known = true;
        break;
    case 37: // HID H10304: 16-bit FC, 19-bit CN
        card.format = "H10304";
        card.fc = (uint32_t)((w >> 20) & 0xFFFF);
        card.cn = (uint32_t)((w >> 1) & 0x7FFFF);
        card.known = true;
        break;
    default:
        break;
    }
    return card;
}
