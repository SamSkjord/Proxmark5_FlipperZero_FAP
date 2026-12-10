#include "simple_readers.h"

extern const SimpleReader simple_reader_em4100;
extern const SimpleReader simple_reader_t5577;
extern const SimpleReader simple_reader_lf_search;
extern const SimpleReader simple_reader_iclass;

const SimpleReader* const simple_readers[] = {
    &simple_reader_lf_search,
    &simple_reader_em4100,
    &simple_reader_t5577,
    &simple_reader_iclass,
};

const size_t simple_reader_count = sizeof(simple_readers) / sizeof(simple_readers[0]);
