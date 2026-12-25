#ifndef CTXPACK_CLIP_H
#define CTXPACK_CLIP_H

#include <stddef.h>

/* Copies UTF-8 text of length `len` to the system clipboard. Returns 1 on success. */
int clip_copy_utf8(const char *data, size_t len, char *err_buf, size_t err_cap);

#endif
