#include <furi.h>
#include <lfrfid/protocols/lfrfid_protocols.h>
#include <toolbox/protocols/protocol_dict.h>
#include "bigbuf.h"
#include "lf_capture.h"
#include "lf_auto.h"
#include "proxmark5_alloc.h"
#include "proxmark5_frame.h"
#include "simple_readers.h"

// Same capture as the EM4100 reader: four RF/64 frames plus the final edge,
// split into blocks that each fit the largest free heap block.
#define LF_SAMPLE_COUNT      ((4U * 64U + 1U) * 64U)
#define LF_SAMPLE_BLOCKS     4U
#define LF_SAMPLES_PER_BLOCK (LF_SAMPLE_COUNT / LF_SAMPLE_BLOCKS)

static uint8_t sample_at(uint8_t* const* samples, size_t index) {
    return samples[index / LF_SAMPLES_PER_BLOCK][index % LF_SAMPLES_PER_BLOCK];
}

static int percentile(const uint16_t histogram[256], size_t rank) {
    size_t sum = 0;
    for(int v = 0; v < 256; v++) {
        sum += histogram[v];
        if(sum > rank) return v;
    }
    return 255;
}

// Distinct (protocol, data) results remembered within one pass. With every
// LF decoder loaded at once, other protocols' partial decodes interleave
// between the real tag's frames, so a match cannot require two *consecutive*
// identical reads the way the single-protocol EM4100 reader could. Instead we
// remember each result and accept one the second time it decodes identically,
// which a repeating tag does and stray decodes rarely do.
#define LF_AUTO_SEEN_MAX 16U

typedef struct {
    ProtocolId proto;
    size_t size;
    uint8_t data[LF_AUTO_DATA_MAX];
} LfSeen;

// Feed one threshold/polarity pass of the capture into every loaded decoder.
// Returns true and fills `match` on the first result seen decode identically
// twice.
static bool decode_pass(
    ProtocolDict* dict,
    uint8_t* const* samples,
    size_t count,
    unsigned lower,
    unsigned upper,
    bool invert,
    LfAutoMatch* match) {
    protocol_dict_decoders_start(dict);
    bool level = samples[0][0] >= upper;
    size_t last_edge = 0;
    LfSeen seen[LF_AUTO_SEEN_MAX];
    size_t seen_count = 0;

    for(size_t i = 1; i < count; i++) {
        uint8_t value = sample_at(samples, i);
        if(level ? value > lower : value < upper) continue;
        const ProtocolId proto =
            protocol_dict_decoders_feed(dict, level ^ invert, (i - last_edge) * 8U);
        level = !level;
        last_edge = i;
        if(proto == PROTOCOL_NO) continue;

        size_t size = protocol_dict_get_data_size(dict, proto);
        if(size == 0 || size > LF_AUTO_DATA_MAX) continue;
        uint8_t current[LF_AUTO_DATA_MAX];
        protocol_dict_get_data(dict, proto, current, size);

        for(size_t s = 0; s < seen_count; s++) {
            if(seen[s].proto != proto || seen[s].size != size ||
               memcmp(seen[s].data, current, size) != 0)
                continue;
            const char* name = protocol_dict_get_name(dict, proto);
            strncpy(match->name, name, LF_AUTO_NAME_MAX - 1);
            match->name[LF_AUTO_NAME_MAX - 1] = '\0';
            memcpy(match->data, current, size);
            match->data_size = size;
            return true;
        }
        if(seen_count < LF_AUTO_SEEN_MAX) {
            seen[seen_count].proto = proto;
            seen[seen_count].size = size;
            memcpy(seen[seen_count].data, current, size);
            seen_count++;
        }
    }
    return false;
}

static int decode_lf(uint8_t* const* samples, size_t count, LfAutoMatch* match) {
    uint16_t histogram[256] = {0};
    for(size_t i = 0; i < count; i++)
        histogram[sample_at(samples, i)]++;
    const int bottom = percentile(histogram, count / 10);
    const int span = percentile(histogram, count * 9 / 10) - bottom;
    if(span < 8) return PM3_ENODATA;

    const ProtocolBase* modes[LFRFIDProtocolMax];
    for(size_t i = 0; i < LFRFIDProtocolMax; i++)
        modes[i] = lfrfid_protocols[i];
    ProtocolDict* dict = protocol_dict_alloc(modes, LFRFIDProtocolMax);
    if(!dict) return PM3_EMALLOC;

    int status = PM3_ENODATA;
    for(int step = 1; step <= 5 && status == PM3_ENODATA; step++) {
        const int center = bottom + span * step / 6;
        for(int divider = 3; divider <= 4 && status == PM3_ENODATA; divider++) {
            const int lower = center - span / divider;
            const int upper = center + span / divider;
            if(lower < 0 || upper > 255) continue;
            for(unsigned invert = 0; invert < 2; invert++) {
                if(proxmark5_frame_operation_cancelled()) {
                    status = PM3_EOPABORTED;
                    break;
                }
                if(decode_pass(dict, samples, count, lower, upper, invert, match)) {
                    status = PM3_SUCCESS;
                    break;
                }
            }
        }
    }
    protocol_dict_free(dict);
    return status;
}

int lf_auto_identify(LfAutoMatch* match) {
    memset(match, 0, sizeof(*match));
    uint8_t* samples[LF_SAMPLE_BLOCKS] = {0};
    int status = PM3_EMALLOC;
    for(size_t i = 0; i < COUNT_OF(samples); i++) {
        samples[i] = proxmark5_try_alloc(LF_SAMPLES_PER_BLOCK);
        if(!samples[i]) goto done;
    }

    status = lf_capture_samples(LF_SAMPLE_COUNT);
    for(size_t i = 0; status == PM3_SUCCESS && i < COUNT_OF(samples); i++) {
        status = bigbuf_download(samples[i], i * LF_SAMPLES_PER_BLOCK, LF_SAMPLES_PER_BLOCK);
    }
    if(status == PM3_SUCCESS) status = decode_lf(samples, LF_SAMPLE_COUNT, match);

done:
    for(size_t i = 0; i < COUNT_OF(samples); i++)
        free(samples[i]);
    return status;
}

static int lf_search_read(SimpleReaderResult* result) {
    LfAutoMatch match;
    int status = lf_auto_identify(&match);
    if(status != PM3_SUCCESS) return status;

    strncpy(result->lines[0], match.name, SIMPLE_READER_LINE_SIZE - 1);
    result->lines[0][SIMPLE_READER_LINE_SIZE - 1] = '\0';
    char* id = result->lines[1];
    int n = snprintf(id, SIMPLE_READER_LINE_SIZE, "ID: ");
    for(size_t i = 0; i < match.data_size && n < (int)SIMPLE_READER_LINE_SIZE - 2; i++)
        n += snprintf(id + n, SIMPLE_READER_LINE_SIZE - n, "%02X", match.data[i]);
    result->line_count = 2;
    return PM3_SUCCESS;
}

const SimpleReader simple_reader_lf_search = {
    .title = "LF Search",
    .prompt = "Hold tag to PM5 LF coil",
    .no_data = "No LF tag found",
    .no_data_hint = "Move tag closer",
    .data_size = LF_AUTO_DATA_MAX,
    .read = lf_search_read,
    .save = NULL,
};
