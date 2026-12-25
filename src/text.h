#ifndef CTXPACK_TEXT_H
#define CTXPACK_TEXT_H

#include <stddef.h>

typedef enum {
    ENC_UTF8     = 0,
    ENC_UTF8_BOM = 1,
    ENC_NON_UTF8 = 2
} TextEncoding;

/*
 * Binary detection separated from UTF-8 validation:
 * Checks up to the first 8 KiB for NUL (0x00) bytes and abnormal control-char
 * ratio (>5%). High bytes (0x80..0xFF) are NOT treated as binary so legacy
 * GBK/ANSI source files are preserved. Note: UTF-16 files contain 0x00 and
 * will be classified as binary.
 */
int text_is_binary(const unsigned char *data, size_t len);

/*
 * Scans the entire loaded text buffer with bit-level UTF-8 validation to
 * distinguish UTF-8, UTF-8 with BOM, and non-UTF-8 (e.g. GBK/ANSI) encodings.
 */
TextEncoding text_detect_encoding(const unsigned char *data, size_t len);

size_t text_skip_utf8_bom(const unsigned char *data, size_t len);
size_t text_count_lines(const char *data, size_t len);

/* Heuristic LLM token estimator (not an exact model-specific BPE tokenizer). */
size_t text_estimate_tokens(const char *data, size_t len);

const char *text_detect_lang(const char *filename);
const char *text_detect_ext_label(const char *filename);

#endif
