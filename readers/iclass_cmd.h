#ifndef ICLASS_CMD_H
#define ICLASS_CMD_H

// iCLASS / PicoPass command structures, copied verbatim from the Proxmark3
// firmware (include/iclass_cmd.h, GPL-3.0-or-later) so the app's CMD_HF_
// ICLASS_READER request and reply match the PM5 firmware byte for byte. The
// vendored pm3_cmd.h does not carry these.

#include "pm3_cmd.h" // PACKED, via common.h

#define FLAG_ICLASS_READER_INIT        0x01
#define FLAG_ICLASS_READER_CLEARTRACE  0x02
#define FLAG_ICLASS_READER_CREDITKEY   0x08
#define FLAG_ICLASS_READER_AIA         0x10
#define FLAG_ICLASS_READER_SHALLOW_MOD 0x20

#ifndef PICOPASS_BLOCK_SIZE
#define PICOPASS_BLOCK_SIZE 8
#endif

typedef struct {
    uint8_t app_limit; //[8]
    uint8_t otp[2]; //[9-10]
    uint8_t block_writelock; //[11]
    uint8_t chip_config; //[12]
    uint8_t mem_config; //[13]
    uint8_t eas; //[14]
    uint8_t fuses; //[15]
} PACKED picopass_conf_block_t;

typedef struct {
    uint8_t csn[PICOPASS_BLOCK_SIZE];
    picopass_conf_block_t conf;
    uint8_t epurse[PICOPASS_BLOCK_SIZE];
    uint8_t key_d[PICOPASS_BLOCK_SIZE];
    uint8_t key_c[PICOPASS_BLOCK_SIZE];
    uint8_t app_issuer_area[PICOPASS_BLOCK_SIZE];
} PACKED picopass_hdr_t;

typedef struct {
    uint8_t csn[8];
    picopass_conf_block_t conf;
    uint8_t app_issuer_area[8];
} PACKED picopass_ns_hdr_t;

// CMD_HF_ICLASS_READER request: FLAG_ICLASS_READER_* in flags, page 0.
typedef struct {
    uint8_t flags;
    uint8_t page;
} PACKED iclass_card_select_t;

// CMD_HF_ICLASS_READER reply: status, then the card header (secure or not).
typedef struct {
    uint8_t status;
    union {
        picopass_hdr_t hdr;
        picopass_ns_hdr_t ns_hdr;
    } header;
} PACKED iclass_card_select_resp_t;

// iCLASS auth request, shared by the dump/read/write commands.
typedef struct {
    uint8_t key[8];
    bool use_raw;
    bool use_elite;
    bool use_credit_key;
    bool use_replay;
    bool send_reply;
    bool do_auth;
    bool shallow_mod;
    uint8_t blockno;
} PACKED iclass_auth_req_t;

// CMD_HF_ICLASS_DUMP request: auth, then the page and block range to read.
typedef struct {
    iclass_auth_req_t req;
    uint8_t page;
    uint8_t start_block;
    uint8_t end_block;
} PACKED iclass_dump_req_t;

// CMD_HF_ICLASS_DUMP reply: the blocks are left in BigBuf at bb_offset.
typedef struct {
    bool isOK;
    uint16_t block_cnt;
    uint32_t bb_offset;
} PACKED iclass_dump_resp_t;

#define ICLASS_SIM_MODE_FULL 3 // simulate the whole card from emulator memory

// CMD_HF_ICLASS_EML_MEMSET request: write len bytes of a card image into the
// PM5 emulator memory at offset; the data follows the header.
typedef struct {
    uint16_t offset;
    uint16_t len;
    uint8_t data[];
} PACKED iclass_eml_memset_t;

// CMD_HF_ICLASS_SIMULATE request: a simulation mode, a count of CSNs, and the
// CSNs themselves. Full mode takes the card from emulator memory.
typedef struct {
    uint8_t sim_type;
    uint8_t num_csns;
    uint8_t send_reply;
    uint8_t rfu;
    uint8_t csns[];
} PACKED iclass_sim_t;

#endif
