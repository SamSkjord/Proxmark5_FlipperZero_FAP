#include <furi.h>
#include <string.h>
#include "../pages/saved_tag_read.h"
#include "bigbuf.h"
#include "iclass_cmd.h"
#include "proxmark5_frame.h"
#include "simple_readers.h"

#define ICLASS_CSN_SIZE    8U
#define ICLASS_CONFIG_SIZE 8U
// The reader reply carries the public picopass header: six 8-byte blocks
// (CSN, config, e-purse, key_d, key_c, AIA). The two key blocks are
// write-only and read back as 0xFF, so this is the card's public memory.
#define ICLASS_HEADER_SIZE ((uint32_t)sizeof(picopass_hdr_t))
#define ICLASS_EPURSE_OFF  (ICLASS_CSN_SIZE + ICLASS_CONFIG_SIZE)
// A full dump is one 8-byte block per block index; the largest card is 256
// blocks (0xFF + 1), i.e. 2 KiB.
#define ICLASS_BLOCK_SIZE    8U
#define ICLASS_DUMP_MAX      (256U * ICLASS_BLOCK_SIZE)
#define ICLASS_TIMEOUT_MS    2000
#define ICLASS_DUMP_TIMEOUT  8000

// The standard iCLASS debit (AA1) key. Diversified per card by the firmware.
static const uint8_t iclass_default_key[8] = {0xAE, 0xA6, 0x84, 0xA6, 0xDA, 0xB2, 0x32, 0x78};

// How many bytes of the last read's result->data are valid, for save(). The
// simple-reader worker calls read() then save() on one thread in sequence, so
// a file-static handoff is safe.
static uint32_t g_iclass_dump_size;

// Last readable block index for a card, from its config block's chip/mem bits,
// matching the Proxmark3 client's card_app2_limit table.
static uint8_t iclass_last_block(const uint8_t* config) {
    static const uint8_t card_app2_limit[8] = {
        0x1f, 0xff, 0xff, 0xff, 0x1f, 0xff, 0xff, 0xff};
    uint8_t chip_config = config[4];
    uint8_t mem_config = config[5];
    uint8_t type = (chip_config & 0x10) >> 2;
    type |= (mem_config & 0x80) >> 6;
    type |= (mem_config & 0x20) >> 5;
    return card_app2_limit[type & 7];
}

// Select an iCLASS / PicoPass card over the PM5 HF field and copy its public
// header (ICLASS_HEADER_SIZE bytes). Returns PM3_SUCCESS, PM3_ENODATA when no
// card answered, PM3_ETIMEOUT on a link stall, or another PM3_E* on error.
static int iclass_read_header(uint8_t* header) {
    iclass_card_select_t req = {
        .flags = FLAG_ICLASS_READER_INIT | FLAG_ICLASS_READER_CLEARTRACE | FLAG_ICLASS_READER_AIA,
        .page = 0,
    };
    PacketResponseNG reply;
    clearCommandBuffer();
    if(!SendCommandNG(CMD_HF_ICLASS_READER, (uint8_t*)&req, sizeof(req))) {
        return proxmark5_frame_operation_cancelled() ? PM3_EOPABORTED : PM3_EIO;
    }
    if(!WaitForResponseTimeout(CMD_HF_ICLASS_READER, &reply, ICLASS_TIMEOUT_MS)) {
        return proxmark5_frame_operation_cancelled() ? PM3_EOPABORTED : PM3_ETIMEOUT;
    }
    if(reply.status != PM3_SUCCESS || reply.length < sizeof(iclass_card_select_resp_t)) {
        return PM3_ENODATA;
    }

    const iclass_card_select_resp_t* resp = (const iclass_card_select_resp_t*)reply.data.asBytes;
    uint8_t zero[ICLASS_CSN_SIZE] = {0};
    if(memcmp(resp->header.hdr.csn, zero, ICLASS_CSN_SIZE) == 0) return PM3_ENODATA;

    memcpy(header, &resp->header.hdr, ICLASS_HEADER_SIZE);
    return PM3_SUCCESS;
}

// Authenticate with the default key and read blocks 0..last into `out`, which
// must hold ICLASS_DUMP_MAX bytes. On success sets *out_size. Returns
// PM3_ENODATA when the default key is rejected (custom-keyed card) so the
// caller can fall back to the public header.
static int iclass_dump_default(const uint8_t* config, uint8_t* out, uint32_t* out_size) {
    uint8_t last = iclass_last_block(config);
    iclass_dump_req_t req = {
        .req =
            {
                .send_reply = true,
                .do_auth = true,
                .blockno = 2,
            },
        .page = 0,
        .start_block = 0,
        .end_block = last,
    };
    memcpy(req.req.key, iclass_default_key, sizeof(req.req.key));

    PacketResponseNG reply;
    clearCommandBuffer();
    if(!SendCommandNG(CMD_HF_ICLASS_DUMP, (uint8_t*)&req, sizeof(req))) {
        return proxmark5_frame_operation_cancelled() ? PM3_EOPABORTED : PM3_EIO;
    }
    if(!WaitForResponseTimeout(CMD_HF_ICLASS_DUMP, &reply, ICLASS_DUMP_TIMEOUT)) {
        return proxmark5_frame_operation_cancelled() ? PM3_EOPABORTED : PM3_ETIMEOUT;
    }
    // Select or auth failure comes back as a non-success status with no payload.
    if(reply.status != PM3_SUCCESS || reply.length < sizeof(iclass_dump_resp_t)) {
        return PM3_ENODATA;
    }

    const iclass_dump_resp_t* resp = (const iclass_dump_resp_t*)reply.data.asBytes;
    uint32_t count = ((uint32_t)last + 1) * ICLASS_BLOCK_SIZE;
    if(count > ICLASS_DUMP_MAX) count = ICLASS_DUMP_MAX;
    int status = bigbuf_download(out, resp->bb_offset, count);
    if(status != PM3_SUCCESS) return status;
    *out_size = count;
    return PM3_SUCCESS;
}

static void iclass_hex_line(char* line, const char* label, const uint8_t* bytes, size_t count) {
    int n = snprintf(line, SIMPLE_READER_LINE_SIZE, "%s", label);
    for(size_t i = 0; i < count && n < (int)SIMPLE_READER_LINE_SIZE - 2; i++)
        n += snprintf(line + n, SIMPLE_READER_LINE_SIZE - n, "%02X", bytes[i]);
}

static int iclass_read(SimpleReaderResult* result) {
    uint8_t header[ICLASS_HEADER_SIZE];
    int status = iclass_read_header(header);
    if(status != PM3_SUCCESS) return status;

    // Try a full dump with the default key; fall back to the public header
    // when the card is keyed differently.
    uint32_t dump_size = 0;
    if(iclass_dump_default(header + ICLASS_CSN_SIZE, result->data, &dump_size) == PM3_SUCCESS &&
       dump_size >= ICLASS_HEADER_SIZE) {
        g_iclass_dump_size = dump_size;
    } else {
        memcpy(result->data, header, ICLASS_HEADER_SIZE);
        g_iclass_dump_size = ICLASS_HEADER_SIZE;
    }

    const uint8_t* h = result->data;
    iclass_hex_line(result->lines[0], "CSN: ", h, ICLASS_CSN_SIZE);
    iclass_hex_line(result->lines[1], "Cfg: ", h + ICLASS_CSN_SIZE, ICLASS_CONFIG_SIZE);
    if(g_iclass_dump_size > ICLASS_HEADER_SIZE) {
        snprintf(
            result->lines[2],
            SIMPLE_READER_LINE_SIZE,
            "Dumped %lu blocks",
            (unsigned long)(g_iclass_dump_size / ICLASS_BLOCK_SIZE));
    } else {
        iclass_hex_line(result->lines[2], "ePrs: ", h + ICLASS_EPURSE_OFF, 8);
    }
    result->line_count = 3;
    return PM3_SUCCESS;
}

static void iclass_save(const uint8_t* data) {
    // data holds g_iclass_dump_size bytes; save borrows it read-only.
    SavedTagRead tag = {.type = SavedTagIclass};
    memcpy(tag.iclass.csn, data, ICLASS_CSN_SIZE);
    memcpy(tag.iclass.config, data + ICLASS_CSN_SIZE, ICLASS_CONFIG_SIZE);
    tag.dump = (uint8_t*)data;
    tag.dump_size = g_iclass_dump_size;
    saved_tag_read_save(&tag);
}

const SimpleReader simple_reader_iclass = {
    .title = "iCLASS Reader",
    .prompt = "Hold tag to PM5 HF coil",
    .no_data = "No iCLASS card",
    .no_data_hint = "Move tag closer",
    .data_size = ICLASS_DUMP_MAX,
    .read = iclass_read,
    .save = iclass_save,
};
