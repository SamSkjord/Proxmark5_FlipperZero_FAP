#ifndef LF_AUTO_H
#define LF_AUTO_H

#include <stddef.h>
#include <stdint.h>

#define LF_AUTO_DATA_MAX 16U
#define LF_AUTO_NAME_MAX 24U

typedef struct {
    char name[LF_AUTO_NAME_MAX]; // matched protocol name, empty if none
    uint8_t data[LF_AUTO_DATA_MAX];
    size_t data_size;
} LfAutoMatch;

// Capture from the PM5 LF coil and identify the tag against every LF protocol
// the Flipper firmware knows. On a match, fills `match` and returns
// PM3_SUCCESS; returns PM3_ENODATA when nothing decoded, or another PM3_E* on
// capture/transfer error. Honours proxmark5_frame_operation_cancelled().
int lf_auto_identify(LfAutoMatch* match);

#endif
