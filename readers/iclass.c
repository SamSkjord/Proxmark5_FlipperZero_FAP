#include <furi.h>
#include <string.h>
#include "../pages/saved_tag_read.h"
#include "iclass_cmd.h"
#include "proxmark5_frame.h"
#include "simple_readers.h"

#define ICLASS_CSN_SIZE     8U
#define ICLASS_CONFIG_SIZE  8U
#define ICLASS_DATA_SIZE    (ICLASS_CSN_SIZE + ICLASS_CONFIG_SIZE)
#define ICLASS_TIMEOUT_MS   2000

// Read an iCLASS / PicoPass card's serial number and config block over the
// PM5 HF field. Returns PM3_SUCCESS with csn/config filled, PM3_ENODATA when
// no card answered, PM3_ETIMEOUT on a link stall, or another PM3_E* on error.
static int iclass_read_csn(uint8_t csn[ICLASS_CSN_SIZE], uint8_t config[ICLASS_CONFIG_SIZE]) {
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

    memcpy(csn, resp->header.hdr.csn, ICLASS_CSN_SIZE);
    memcpy(config, &resp->header.hdr.conf, ICLASS_CONFIG_SIZE);
    return PM3_SUCCESS;
}

static int iclass_read(SimpleReaderResult* result) {
    uint8_t csn[ICLASS_CSN_SIZE];
    uint8_t config[ICLASS_CONFIG_SIZE];
    int status = iclass_read_csn(csn, config);
    if(status != PM3_SUCCESS) return status;

    memcpy(result->data, csn, ICLASS_CSN_SIZE);
    memcpy(result->data + ICLASS_CSN_SIZE, config, ICLASS_CONFIG_SIZE);

    char* line = result->lines[0];
    int n = snprintf(line, SIMPLE_READER_LINE_SIZE, "CSN: ");
    for(size_t i = 0; i < ICLASS_CSN_SIZE && n < (int)SIMPLE_READER_LINE_SIZE - 2; i++)
        n += snprintf(line + n, SIMPLE_READER_LINE_SIZE - n, "%02X", csn[i]);

    line = result->lines[1];
    n = snprintf(line, SIMPLE_READER_LINE_SIZE, "Cfg: ");
    for(size_t i = 0; i < ICLASS_CONFIG_SIZE && n < (int)SIMPLE_READER_LINE_SIZE - 2; i++)
        n += snprintf(line + n, SIMPLE_READER_LINE_SIZE - n, "%02X", config[i]);
    result->line_count = 2;
    return PM3_SUCCESS;
}

static void iclass_save(const uint8_t* data) {
    SavedTagRead tag = {.type = SavedTagIclass};
    memcpy(tag.iclass.csn, data, ICLASS_CSN_SIZE);
    memcpy(tag.iclass.config, data + ICLASS_CSN_SIZE, ICLASS_CONFIG_SIZE);
    saved_tag_read_save(&tag);
}

const SimpleReader simple_reader_iclass = {
    .title = "iCLASS Reader",
    .prompt = "Hold tag to PM5 HF coil",
    .no_data = "No iCLASS card",
    .no_data_hint = "Move tag closer",
    .data_size = ICLASS_DATA_SIZE,
    .read = iclass_read,
    .save = iclass_save,
};
