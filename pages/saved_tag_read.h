#ifndef SAVED_TAG_READ_H
#define SAVED_TAG_READ_H

#include <furi.h>
#include "pm3_cmd.h"

typedef enum {
    SavedTagHf14a,
    SavedTagHitag2,
    SavedTagT5577,
    SavedTagIclass,
    SavedTagMifareClassic,
} SavedTagType;

// iCLASS identity: the 8-byte card serial number and its 8-byte config block.
typedef struct {
    uint8_t csn[8];
    uint8_t config[8];
} SavedIclass;

// MIFARE Classic identity: the 14a select plus how many 16-byte blocks the
// dump (when present) holds: 64 for 1K, 128 for 2K, 256 for 4K.
typedef struct {
    iso14a_card_select_t card;
    uint16_t block_count;
} SavedMifareClassic;

// A saved read. For SavedTagIclass and SavedTagMifareClassic the full memory,
// when it was read, lives in `dump` (dump_size bytes), owned by the record;
// identity-only reads leave dump NULL. Pass the record through
// saved_tag_read_free() to release the dump.
typedef struct {
    SavedTagType type;
    union {
        iso14a_card_select_t hf14a;
        uint32_t hitag2_uid;
        uint8_t t5577_config[4];
        SavedIclass iclass;
        SavedMifareClassic mifare;
    };
    uint8_t* dump;
    uint32_t dump_size;
} SavedTagRead;

void saved_tag_read_save(const SavedTagRead* tag);
bool saved_tag_read_browse(FuriString* text);
// Release an owned dump. Safe on a zeroed or dump-less record.
void saved_tag_read_free(SavedTagRead* tag);

#endif
