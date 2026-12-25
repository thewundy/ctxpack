#ifndef CTXPACK_BUF_H
#define CTXPACK_BUF_H

#include <stddef.h>

/* Growable NUL-terminated byte buffer with sticky out-of-memory tracking. */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int oom;
} CtxBuf;

void buf_init(CtxBuf *b);
void buf_free(CtxBuf *b);
void buf_clear(CtxBuf *b);

/* Ensures capacity for at least `extra` additional bytes plus trailing NUL. */
int buf_reserve(CtxBuf *b, size_t extra);
int buf_append(CtxBuf *b, const char *s, size_t n);
int buf_puts(CtxBuf *b, const char *s);
int buf_putc(CtxBuf *b, char c);
int buf_printf(CtxBuf *b, const char *fmt, ...);

#endif
