#ifndef SIMPLE_READERS_H
#define SIMPLE_READERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SIMPLE_READER_MAX_LINES 3U
#define SIMPLE_READER_LINE_SIZE 32U
#define EM4100_ID_BYTES         5U

typedef struct {
    char lines[SIMPLE_READER_MAX_LINES][SIMPLE_READER_LINE_SIZE];
    size_t line_count;
    uint8_t* data;
    size_t data_len; // valid bytes in data; defaults to 0, set by readers that emulate
} SimpleReaderResult;

typedef struct {
    const char* title;
    const char* prompt;
    const char* no_data;
    const char* no_data_hint;
    size_t data_size;
    int (*read)(SimpleReaderResult* result);
    void (*save)(const uint8_t* data);
    // Optional: emulate the read card through the PM5 until *cancel. NULL when
    // the reader cannot emulate.
    int (*emulate)(const uint8_t* data, size_t len, const volatile bool* cancel);
} SimpleReader;

extern const SimpleReader* const simple_readers[];
extern const size_t simple_reader_count;

#endif
