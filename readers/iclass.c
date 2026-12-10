#include <furi.h>
#include <string.h>
#include "../pages/saved_tag_read.h"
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
#define ICLASS_TIMEOUT_MS  2000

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
    // No card present replies with a non-success status and no payload.
    if(reply.status != PM3_SUCCESS || reply.length < sizeof(iclass_card_select_resp_t)) {
        return PM3_ENODATA;
    }

    const iclass_card_select_resp_t* resp = (const iclass_card_select_resp_t*)reply.data.asBytes;
    uint8_t zero[ICLASS_CSN_SIZE] = {0};
    if(memcmp(resp->header.hdr.csn, zero, ICLASS_CSN_SIZE) == 0) return PM3_ENODATA;

    memcpy(header, &resp->header.hdr, ICLASS_HEADER_SIZE);
    return PM3_SUCCESS;
}

static void iclass_hex_line(char* line, const char* label, const uint8_t* bytes, size_t count) {
    int n = snprintf(line, SIMPLE_READER_LINE_SIZE, "%s", label);
    for(size_t i = 0; i < count && n < (int)SIMPLE_READER_LINE_SIZE - 2; i++)
        n += snprintf(line + n, SIMPLE_READER_LINE_SIZE - n, "%02X", bytes[i]);
}

static int iclass_read(SimpleReaderResult* result) {
    int status = iclass_read_header(result->data);
    if(status != PM3_SUCCESS) return status;

    const uint8_t* h = result->data;
    iclass_hex_line(result->lines[0], "CSN: ", h, ICLASS_CSN_SIZE);
    iclass_hex_line(result->lines[1], "Cfg: ", h + ICLASS_CSN_SIZE, ICLASS_CONFIG_SIZE);
    iclass_hex_line(result->lines[2], "ePrs: ", h + ICLASS_EPURSE_OFF, 8);
    result->line_count = 3;
    return PM3_SUCCESS;
}

static void iclass_save(const uint8_t* data) {
    // data is the ICLASS_HEADER_SIZE-byte header; save borrows it read-only.
    SavedTagRead tag = {.type = SavedTagIclass};
    memcpy(tag.iclass.csn, data, ICLASS_CSN_SIZE);
    memcpy(tag.iclass.config, data + ICLASS_CSN_SIZE, ICLASS_CONFIG_SIZE);
    tag.dump = (uint8_t*)data;
    tag.dump_size = ICLASS_HEADER_SIZE;
    saved_tag_read_save(&tag);
}

const SimpleReader simple_reader_iclass = {
    .title = "iCLASS Reader",
    .prompt = "Hold tag to PM5 HF coil",
    .no_data = "No iCLASS card",
    .no_data_hint = "Move tag closer",
    .data_size = ICLASS_HEADER_SIZE,
    .read = iclass_read,
    .save = iclass_save,
};
