#include "buf.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void buf_init(CtxBuf *b) {
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->oom = 0;
}

void buf_free(CtxBuf *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->oom = 0;
}

void buf_clear(CtxBuf *b) {
    b->len = 0;
    if (b->data) {
        b->data[0] = '\0';
    }
}

int buf_reserve(CtxBuf *b, size_t extra) {
    if (b->oom) {
        return 0;
    }
    if (extra > SIZE_MAX - b->len - 1) {
        b->oom = 1;
        return 0;
    }
    size_t need = b->len + extra + 1;
    if (need <= b->cap) {
        return 1;
    }
    size_t new_cap = b->cap ? b->cap : 256;
    while (new_cap < need) {
        if (new_cap > SIZE_MAX / 2) {
            new_cap = need;
            break;
        }
        new_cap *= 2;
    }
    char *p = (char *)realloc(b->data, new_cap);
    if (!p) {
        b->oom = 1;
        return 0;
    }
    b->data = p;
    b->cap = new_cap;
    return 1;
}

int buf_append(CtxBuf *b, const char *s, size_t n) {
    if (n == 0) {
        return !b->oom;
    }
    if (!buf_reserve(b, n)) {
        return 0;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 1;
}

int buf_puts(CtxBuf *b, const char *s) {
    return buf_append(b, s, strlen(s));
}

int buf_putc(CtxBuf *b, char c) {
    if (!buf_reserve(b, 1)) {
        return 0;
    }
    b->data[b->len++] = c;
    b->data[b->len] = '\0';
    return 1;
}

int buf_printf(CtxBuf *b, const char *fmt, ...) {
    if (b->oom) {
        return 0;
    }
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) {
        va_end(ap2);
        return 0;
    }
    if (!buf_reserve(b, (size_t)n)) {
        va_end(ap2);
        return 0;
    }
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    b->len += (size_t)n;
    return 1;
}
