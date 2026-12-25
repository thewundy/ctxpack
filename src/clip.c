#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#endif

#include "clip.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

int clip_copy_utf8(const char *data, size_t len, char *err_buf, size_t err_cap) {
    if (!data) {
        data = "";
        len = 0;
    }
    if (len > (size_t)INT_MAX) {
        snprintf(err_buf, err_cap, "output too large for Windows clipboard");
        return 0;
    }
    int wlen = len > 0 ? MultiByteToWideChar(CP_UTF8, 0, data, (int)len, NULL, 0) : 0;
    if (len > 0 && wlen <= 0) {
        snprintf(err_buf, err_cap, "failed to convert UTF-8 text to UTF-16");
        return 0;
    }

    HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, ((size_t)wlen + 1) * sizeof(wchar_t));
    if (!hmem) {
        snprintf(err_buf, err_cap, "GlobalAlloc failed for clipboard");
        return 0;
    }
    wchar_t *dst = (wchar_t *)GlobalLock(hmem);
    if (!dst) {
        GlobalFree(hmem);
        snprintf(err_buf, err_cap, "GlobalLock failed for clipboard");
        return 0;
    }
    if (wlen > 0) {
        if (MultiByteToWideChar(CP_UTF8, 0, data, (int)len, dst, wlen) <= 0) {
            GlobalUnlock(hmem);
            GlobalFree(hmem);
            snprintf(err_buf, err_cap, "UTF-8 to UTF-16 conversion failed");
            return 0;
        }
    }
    dst[wlen] = L'\0';
    GlobalUnlock(hmem);

    int opened = 0;
    for (int tries = 0; tries < 5; ++tries) {
        if (OpenClipboard(NULL)) {
            opened = 1;
            break;
        }
        Sleep(10);
    }
    if (!opened) {
        GlobalFree(hmem);
        snprintf(err_buf, err_cap, "could not open Windows clipboard");
        return 0;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, hmem)) {
        CloseClipboard();
        GlobalFree(hmem);
        snprintf(err_buf, err_cap, "SetClipboardData failed");
        return 0;
    }
    CloseClipboard();
    return 1;
}
#else
#include <stdlib.h>

static int try_cmd(const char *cmd, const char *data, size_t len) {
    FILE *fp = popen(cmd, "w");
    if (!fp) {
        return 0;
    }
    size_t wr = len ? fwrite(data, 1, len, fp) : 0;
    int rc = pclose(fp);
    return (wr == len) && (rc == 0);
}

int clip_copy_utf8(const char *data, size_t len, char *err_buf, size_t err_cap) {
    if (!data) {
        data = "";
        len = 0;
    }
#ifdef __APPLE__
    if (try_cmd("pbcopy", data, len)) return 1;
#else
    if (getenv("WAYLAND_DISPLAY") && try_cmd("wl-copy 2>/dev/null", data, len)) return 1;
    if (try_cmd("xclip -selection clipboard 2>/dev/null", data, len)) return 1;
    if (try_cmd("xsel --clipboard --input 2>/dev/null", data, len)) return 1;
#endif
    snprintf(err_buf, err_cap, "no clipboard utility available (install wl-copy, xclip, or xsel)");
    return 0;
}
#endif
