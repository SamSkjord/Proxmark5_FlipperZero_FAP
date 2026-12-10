#include <furi.h>
#include <string.h>
#include "../pages/saved_tag_read.h"
#include "hf14a_type.h"
#include "mifare_cmd.h"
#include "proxmark5_frame.h"
#include "simple_readers.h"

#define MF_BLOCK_SIZE   16U
#define MF_READ_TIMEOUT 1500
#define MF_MAX_BLOCKS   256U // 4K
#define MF_DUMP_MAX     (MF_MAX_BLOCKS * MF_BLOCK_SIZE)

static const uint8_t mf_default_key[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// The last read's card select and block count, for save(). Set in read(),
// used in save() on the same worker thread in sequence.
static iso14a_card_select_t g_mf_card;
static uint16_t g_mf_blocks;

// Block count by SAK: Mini 20, 1K 64, 2K 128, 4K 256. Unknown SAK assumes 1K.
static uint16_t mf_block_count(uint8_t sak) {
    switch(sak) {
    case 0x09:
        return 20;
    case 0x19:
        return 128;
    case 0x18:
        return 256;
    default:
        return 64;
    }
}

static int mf_select(iso14a_card_select_t* card) {
    iso14a_raw_cmd_t cmd = {
        .flags = ISO14A_CONNECT | ISO14A_CLEARTRACE,
        .timeout = 0,
        .wait_us = 0,
        .len = 0,
        .lenbits = 0,
    };
    PacketResponseNG reply;
    clearCommandBuffer();
    if(!SendCommandNG(CMD_HF_ISO14443A_READER, (uint8_t*)&cmd, sizeof(cmd))) {
        return proxmark5_frame_operation_cancelled() ? PM3_EOPABORTED : PM3_EIO;
    }
    if(!WaitForResponseTimeout(CMD_HF_ISO14443A_READER, &reply, MF_READ_TIMEOUT)) {
        return proxmark5_frame_operation_cancelled() ? PM3_EOPABORTED : PM3_ETIMEOUT;
    }
    if(reply.status != PM3_SUCCESS ||
       reply.length < sizeof(iso14a_raw_resp_t) + sizeof(iso14a_card_select_t)) {
        return PM3_ESOFT;
    }
    // The real found/not-found signal is the header's sel byte; the card struct
    // follows it.
    const iso14a_raw_resp_t* hdr = (const iso14a_raw_resp_t*)reply.data.asBytes;
    if(hdr->sel == 0) return PM3_ENODATA;
    memcpy(card, reply.data.asBytes + sizeof(iso14a_raw_resp_t), sizeof(*card));
    return PM3_SUCCESS;
}

static int mf_read_block(uint8_t blockno, uint8_t keytype, uint8_t out[MF_BLOCK_SIZE]) {
    mf_readblock_t req = {.blockno = blockno, .keytype = keytype};
    memcpy(req.key, mf_default_key, sizeof(req.key));
    PacketResponseNG reply;
    clearCommandBuffer();
    if(!SendCommandNG(CMD_HF_MIFARE_READBL, (uint8_t*)&req, sizeof(req))) return PM3_EIO;
    if(!WaitForResponseTimeout(CMD_HF_MIFARE_READBL, &reply, MF_READ_TIMEOUT)) return PM3_ETIMEOUT;
    if(reply.status != PM3_SUCCESS || reply.length < MF_BLOCK_SIZE) return PM3_ESOFT;
    memcpy(out, reply.data.asBytes, MF_BLOCK_SIZE);
    return PM3_SUCCESS;
}

static int mifare_read(SimpleReaderResult* result) {
    iso14a_card_select_t card;
    int status = mf_select(&card);
    if(status != PM3_SUCCESS) return status;

    uint16_t blocks = mf_block_count(card.sak);
    unsigned read_ok = 0;
    for(uint16_t b = 0; b < blocks; b++) {
        if(proxmark5_frame_operation_cancelled()) return PM3_EOPABORTED;
        uint8_t* dst = result->data + (b * MF_BLOCK_SIZE);
        // Try the default key as A, then as B; mark unreadable blocks with 0xFF.
        if(mf_read_block((uint8_t)b, 0, dst) == PM3_SUCCESS ||
           mf_read_block((uint8_t)b, 1, dst) == PM3_SUCCESS) {
            read_ok++;
        } else {
            memset(dst, 0xFF, MF_BLOCK_SIZE);
        }
    }

    g_mf_card = card;
    g_mf_blocks = blocks;
    result->data_len = (size_t)blocks * MF_BLOCK_SIZE;

    char* uid = result->lines[0];
    int n = snprintf(uid, SIMPLE_READER_LINE_SIZE, "UID: ");
    for(size_t i = 0; i < card.uidlen && n < (int)SIMPLE_READER_LINE_SIZE - 2; i++)
        n += snprintf(uid + n, SIMPLE_READER_LINE_SIZE - n, "%02X", card.uid[i]);

    uint16_t atqa = (uint16_t)card.atqa[1] << 8 | card.atqa[0];
    snprintf(result->lines[1], SIMPLE_READER_LINE_SIZE, "%s", hf14a_card_type(atqa, card.sak, card.ats_len > 0));
    snprintf(
        result->lines[2], SIMPLE_READER_LINE_SIZE, "Read %u/%u blocks", read_ok, (unsigned)blocks);
    result->line_count = 3;
    return PM3_SUCCESS;
}

static void mifare_save(const uint8_t* data) {
    SavedTagRead tag = {.type = SavedTagMifareClassic};
    tag.mifare.card = g_mf_card;
    tag.mifare.block_count = g_mf_blocks;
    tag.dump = (uint8_t*)data;
    tag.dump_size = (uint32_t)g_mf_blocks * MF_BLOCK_SIZE;
    saved_tag_read_save(&tag);
}

const SimpleReader simple_reader_mifare = {
    .title = "MIFARE Classic",
    .prompt = "Hold tag to PM5 HF coil",
    .no_data = "No MIFARE card",
    .no_data_hint = "Move tag closer",
    .data_size = MF_DUMP_MAX,
    .read = mifare_read,
    .save = mifare_save,
};
