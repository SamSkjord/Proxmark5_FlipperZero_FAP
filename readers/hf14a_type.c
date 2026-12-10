#include "hf14a_type.h"

// SAK bit masks (ISO/IEC 14443-3). b3 (0x04) marks an incomplete UID during
// cascade and is not part of a final SAK, so it is ignored here.
#define SAK_B1 0x01u
#define SAK_B2 0x02u
#define SAK_B4 0x08u
#define SAK_B5 0x10u
#define SAK_B6 0x20u

// ATQA bit 6 is set for a 7- or 10-byte (cascade level 2+) UID.
#define ATQA_UID_CL2 0x0040u

const char* hf14a_card_type(uint16_t atqa, uint8_t sak, bool has_ats) {
    const bool cl2 = (atqa & ATQA_UID_CL2) != 0;

    if(sak & SAK_B2) {
        // ISO 14443-4 compliant from SAK alone (rare outside the b6 path below).
        return "ISO 14443-4";
    }

    if(sak & SAK_B4) {
        if(sak & SAK_B5) {
            if(sak & SAK_B1) return "MIFARE Classic 2K"; // 0x19
            if(sak & SAK_B6) return "SmartMX + Classic 4K"; // 0x38
            if(has_ats) return "MIFARE Plus/Classic 4K"; // 0x18 + ATS
            return cl2 ? "MIFARE Classic 4K (7B)" : "MIFARE Classic 4K"; // 0x18
        }
        if(sak & SAK_B1) return cl2 ? "MIFARE Mini 0.3K (7B)" : "MIFARE Mini 0.3K"; // 0x09
        if(sak & SAK_B6) return "SmartMX + Classic 1K"; // 0x28
        if(has_ats) return "MIFARE Plus/Classic 1K"; // 0x08 + ATS
        return cl2 ? "MIFARE Classic 1K (7B)" : "MIFARE Classic 1K"; // 0x08
    }

    if(sak & SAK_B5) {
        return (sak & SAK_B1) ? "MIFARE Plus 4K SL2" : "MIFARE Plus 2K SL2"; // 0x11 / 0x10
    }

    if(sak & SAK_B1) return "TNP3xxx"; // 0x01

    if(sak & SAK_B6) {
        // 0x20: ISO 14443-4. DESFire, MIFARE Plus SL3, JCOP and friends; which
        // one needs a GetVersion exchange to tell apart.
        return "MIFARE DESFire / Plus SL3";
    }

    // SAK 0x00: MIFARE Ultralight / NTAG family, or an ISO 14443-4 card that
    // only distinguishes itself through its ATS.
    if(has_ats) return "ISO 14443-4";
    return "MIFARE Ultralight / NTAG";
}
