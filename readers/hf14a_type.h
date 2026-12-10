#ifndef HF14A_TYPE_H
#define HF14A_TYPE_H

#include <stdbool.h>
#include <stdint.h>

// Name an ISO 14443-A card from the SAK/ATQA an anticollision + select
// returns, after NXP AN10833 and the Proxmark3 client's `hf 14a` decision
// tree. Trimmed to what a UID + ATQA + SAK + "has ATS" tells us: the exact
// MIFARE Plus level and DESFire generation need a GetVersion exchange this
// does not do, so those fall back to a family name.
//
// atqa is the two ATQA bytes as a 16-bit value, MSB first (atqa[1] << 8 |
// atqa[0]). Always returns a non-empty static string; never NULL.
const char* hf14a_card_type(uint16_t atqa, uint8_t sak, bool has_ats);

#endif
