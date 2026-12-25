#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#endif

#include "fs.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

static char *xstrdup(const char *s) {
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (!p) {
        return NULL;
    }
    memcpy(p, s, n + 1);
    return p;
}

static char *join_path(const char *a, const char *b) {
    if (!a || !*a) {
        return xstrdup(b);
    }
    size_t al = strlen(a);
    size_t bl = strlen(b);
    int has_sep = (a[al - 1] == '/' || a[al - 1] == '\\');
    char *out = (char *)malloc(al + (has_sep ? 0 : 1) + bl + 1);
    if (!out) {
        return NULL;
    }
    memcpy(out, a, al);
    size_t pos = al;
    if (!has_sep) {
        out[pos++] = '/';
    }
    memcpy(out + pos, b, bl + 1);
    return out;
}

#ifdef _WIN32
static wchar_t *utf8_to_wide(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (n <= 0) {
        return NULL;
    }
    wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (!w) {
        return NULL;
    }
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) <= 0) {
        free(w);
        return NULL;
    }
    return w;
}

static char *wide_to_utf8(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) {
        return NULL;
    }
    char *s = (char *)malloc((size_t)n);
    if (!s) {
        return NULL;
    }
    if (WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL) <= 0) {
        free(s);
        return NULL;
    }
    return s;
}

/*
 * Transcodes legacy ANSI (system CP_ACP, e.g. CP936 on Simplified Chinese Windows)
 * bytes into UTF-8 using explicit lengths and strict MB_ERR_INVALID_CHARS checks.
 */
static int try_ansi_to_utf8(const char *src, size_t src_len, char **out_utf8, size_t *out_len) {
    if (!src || src_len == 0 || src_len > (size_t)INT_MAX) {
        return 0;
    }
    int wlen = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, src, (int)src_len, NULL, 0);
    if (wlen <= 0) {
        return 0;
    }
    wchar_t *wbuf = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wbuf) {
        return 0;
    }
    if (MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, src, (int)src_len, wbuf, wlen) <= 0) {
        free(wbuf);
        return 0;
    }
    int ulen = WideCharToMultiByte(CP_UTF8, 0, wbuf, wlen, NULL, 0, NULL, NULL);
    if (ulen <= 0) {
        free(wbuf);
        return 0;
    }
    char *ubuf = (char *)malloc((size_t)ulen + 1);
    if (!ubuf) {
        free(wbuf);
        return 0;
    }
    if (WideCharToMultiByte(CP_UTF8, 0, wbuf, wlen, ubuf, ulen, NULL, NULL) <= 0) {
        free(ubuf);
        free(wbuf);
        return 0;
    }
    free(wbuf);
    ubuf[ulen] = '\0';
    *out_utf8 = ubuf;
    *out_len = (size_t)ulen;
    return 1;
}

static char *resolve_full_path(const char *path) {
    if (!path || !*path) {
        return NULL;
    }
    wchar_t *w = utf8_to_wide(path);
    if (!w) {
        return NULL;
    }
    DWORD need = GetFullPathNameW(w, 0, NULL, NULL);
    if (need == 0) {
        free(w);
        return NULL;
    }
    wchar_t *buf = (wchar_t *)malloc(((size_t)need + 1) * sizeof(wchar_t));
    if (!buf) {
        free(w);
        return NULL;
    }
    DWORD got = GetFullPathNameW(w, need + 1, buf, NULL);
    free(w);
    if (got == 0) {
        free(buf);
        return NULL;
    }
    char *utf8 = wide_to_utf8(buf);
    free(buf);
    if (!utf8) {
        return NULL;
    }
    for (char *p = utf8; *p; ++p) {
        if (*p == '\\') {
            *p = '/';
        }
    }
    return utf8;
}

static char *canonicalize_path(const char *path) {
    char *utf8 = resolve_full_path(path);
    if (!utf8) {
        return NULL;
    }
    for (char *p = utf8; *p; ++p) {
        *p = (char)tolower((unsigned char)*p);
    }
    return utf8;
}
#else
/*
 * Resolves `path` to an absolute path even when the target file does not yet exist
 * (e.g. `-o out.md`) by resolving the parent directory first and re-attaching basename.
 */
static char *resolve_full_path(const char *path) {
    if (!path || !*path) {
        return NULL;
    }
    if (fs_path_exists(path, NULL)) {
        char *resolved = realpath(path, NULL);
        if (resolved) {
            return resolved;
        }
    }
    const char *slash = strrchr(path, '/');
    char *dir_part = NULL;
    const char *base_part = path;
    if (slash) {
        size_t dlen = (slash == path) ? 1 : (size_t)(slash - path);
        dir_part = (char *)malloc(dlen + 1);
        if (!dir_part) {
            return NULL;
        }
        memcpy(dir_part, path, dlen);
        dir_part[dlen] = '\0';
        base_part = slash + 1;
    } else {
        dir_part = xstrdup(".");
        if (!dir_part) {
            return NULL;
        }
    }
    char *dir_real = realpath(dir_part, NULL);
    if (!dir_real) {
        char *cwd = getcwd(NULL, 0);
        if (cwd && dir_part[0] != '/') {
            char *joined = join_path(cwd, path);
            free(cwd);
            free(dir_part);
            return joined;
        }
        free(cwd);
        free(dir_part);
        return xstrdup(path);
    }
    free(dir_part);
    char *full = join_path(dir_real, base_part);
    free(dir_real);
    return full;
}

static char *canonicalize_path(const char *path) {
    return resolve_full_path(path);
}
#endif

void fs_init_console(ConsoleState *st) {
    memset(st, 0, sizeof(*st));
#ifdef _WIN32
    st->prev_out_cp = GetConsoleOutputCP();
    st->prev_in_cp = GetConsoleCP();
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    int tty = _isatty(_fileno(stderr)) != 0;
    if (tty) {
        HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
        if (h != INVALID_HANDLE_VALUE && h != NULL) {
            DWORD mode = 0;
            if (GetConsoleMode(h, &mode)) {
                st->prev_err_mode = mode;
                st->saved_err_mode = 1;
                SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
            }
        }
    }
    st->stderr_is_tty = tty;
#else
    st->stderr_is_tty = isatty(STDERR_FILENO) != 0;
#endif
}

void fs_restore_console(const ConsoleState *st) {
#ifdef _WIN32
    if (!st) {
        return;
    }
    if (st->saved_err_mode) {
        HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
        if (h != INVALID_HANDLE_VALUE && h != NULL) {
            SetConsoleMode(h, (DWORD)st->prev_err_mode);
        }
    }
    if (st->prev_out_cp != 0) {
        SetConsoleOutputCP(st->prev_out_cp);
    }
    if (st->prev_in_cp != 0) {
        SetConsoleCP(st->prev_in_cp);
    }
#else
    (void)st;
#endif
}

double fs_now_ms(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq;
    static int inited = 0;
    if (!inited) {
        QueryPerformanceFrequency(&freq);
        inited = 1;
    }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1000.0 / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
#endif
}

int fs_get_utf8_args(int *argc, char ***argv) {
#ifdef _WIN32
    int wargc = 0;
    LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
    if (!wargv) {
        return 0;
    }
    char **uargv = (char **)calloc((size_t)wargc + 1, sizeof(char *));
    if (!uargv) {
        LocalFree(wargv);
        return 0;
    }
    for (int i = 0; i < wargc; ++i) {
        uargv[i] = wide_to_utf8(wargv[i]);
        if (!uargv[i]) {
            for (int j = 0; j < i; ++j) {
                free(uargv[j]);
            }
            free(uargv);
            LocalFree(wargv);
            return 0;
        }
    }
    LocalFree(wargv);
    *argc = wargc;
    *argv = uargv;
    return 1;
#else
    (void)argc;
    (void)argv;
    return 0;
#endif
}

void fs_free_utf8_args(int argc, char **argv) {
#ifdef _WIN32
    if (!argv) {
        return;
    }
    for (int i = 0; i < argc; ++i) {
        free(argv[i]);
    }
    free(argv);
#else
    (void)argc;
    (void)argv;
#endif
}

static FILE *open_utf8(const char *path, const char *mode) {
#ifdef _WIN32
    wchar_t *wpath = utf8_to_wide(path);
    wchar_t *wmode = utf8_to_wide(mode);
    if (!wpath || !wmode) {
        free(wpath);
        free(wmode);
        return NULL;
    }
    FILE *fp = _wfopen(wpath, wmode);
    free(wpath);
    free(wmode);
    return fp;
#else
    return fopen(path, mode);
#endif
}

int fs_read_file_all(const char *path, char **out_data, size_t *out_len) {
    FILE *fp = open_utf8(path, "rb");
    if (!fp) {
        return 0;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return 0;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return 0;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return 0;
    }
    size_t ulen = (size_t)sz;
    char *buf = (char *)malloc(ulen + 1);
    if (!buf) {
        fclose(fp);
        return 0;
    }
    size_t rd = ulen ? fread(buf, 1, ulen, fp) : 0;
    int ferr = ferror(fp);
    fclose(fp);
    if (ferr) {
        free(buf);
        return 0;
    }
    buf[rd] = '\0';
    *out_data = buf;
    *out_len = rd;
    return 1;
}

int fs_write_file_all(const char *path, const char *data, size_t len) {
    FILE *fp = open_utf8(path, "wb");
    if (!fp) {
        return 0;
    }
    size_t wr = len ? fwrite(data, 1, len, fp) : 0;
    int ok = (wr == len) && (ferror(fp) == 0);
    if (fclose(fp) != 0) {
        ok = 0;
    }
    return ok;
}

int fs_path_exists(const char *path, int *is_dir) {
#ifdef _WIN32
    wchar_t *w = utf8_to_wide(path);
    if (!w) {
        return 0;
    }
    DWORD attr = GetFileAttributesW(w);
    free(w);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        return 0;
    }
    if (is_dir) {
        *is_dir = (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }
    return 1;
#else
    struct stat st;
    if (stat(path, &st) != 0) {
        return 0;
    }
    if (is_dir) {
        *is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
    }
    return 1;
#endif
}

static FsNode *node_new(const char *name, const char *rel_path, int is_dir) {
    FsNode *n = (FsNode *)calloc(1, sizeof(FsNode));
    if (!n) {
        return NULL;
    }
    n->name = xstrdup(name);
    n->rel_path = xstrdup(rel_path);
    if (!n->name || !n->rel_path) {
        free(n->name);
        free(n->rel_path);
        free(n);
        return NULL;
    }
    n->is_dir = is_dir;
    return n;
}

static void node_free(FsNode *n) {
    if (!n) {
        return;
    }
    for (size_t i = 0; i < n->child_count; ++i) {
        node_free(n->children[i]);
    }
    free(n->children);
    free(n->content);
    free(n->name);
    free(n->rel_path);
    free(n);
}

static int node_add_child(FsNode *parent, FsNode *child) {
    if (parent->child_count == parent->child_cap) {
        size_t new_cap = parent->child_cap ? parent->child_cap * 2 : 8;
        FsNode **p = (FsNode **)realloc(parent->children, new_cap * sizeof(FsNode *));
        if (!p) {
            return 0;
        }
        parent->children = p;
        parent->child_cap = new_cap;
    }
    parent->children[parent->child_count++] = child;
    return 1;
}

static int push_file_ref(WalkResult *res, FsNode *file_node) {
    if (res->file_count == res->file_cap) {
        size_t new_cap = res->file_cap ? res->file_cap * 2 : 32;
        FsNode **p = (FsNode **)realloc(res->files, new_cap * sizeof(FsNode *));
        if (!p) {
            return 0;
        }
        res->files = p;
        res->file_cap = new_cap;
    }
    res->files[res->file_count++] = file_node;
    return 1;
}

typedef struct {
    char *name;
    int is_dir;
    size_t file_size;
    int is_symlink;
} DirEntry;

static int cmp_dir_entry(const void *a, const void *b) {
    const DirEntry *ea = (const DirEntry *)a;
    const DirEntry *eb = (const DirEntry *)b;
    if (ea->is_dir != eb->is_dir) {
        return eb->is_dir - ea->is_dir;
    }
    return strcmp(ea->name, eb->name);
}

static int read_dir_entries(const char *dir_path, DirEntry **out_list, size_t *out_count) {
    *out_list = NULL;
    *out_count = 0;
    size_t cap = 0;

#ifdef _WIN32
    char *pattern = join_path(dir_path, "*");
    if (!pattern) {
        return 0;
    }
    wchar_t *wpat = utf8_to_wide(pattern);
    free(pattern);
    if (!wpat) {
        return 0;
    }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(wpat, &fd);
    free(wpat);
    if (h == INVALID_HANDLE_VALUE) {
        return 1;
    }
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
            continue;
        }
        char *name = wide_to_utf8(fd.cFileName);
        if (!name) {
            FindClose(h);
            return 0;
        }
        if (*out_count == cap) {
            size_t new_cap = cap ? cap * 2 : 16;
            DirEntry *p = (DirEntry *)realloc(*out_list, new_cap * sizeof(DirEntry));
            if (!p) {
                free(name);
                FindClose(h);
                return 0;
            }
            *out_list = p;
            cap = new_cap;
        }
        unsigned long long sz = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        (*out_list)[*out_count].name = name;
        (*out_list)[*out_count].is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        (*out_list)[*out_count].is_symlink = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        (*out_list)[*out_count].file_size = (size_t)sz;
        (*out_count)++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir_path);
    if (!d) {
        return 1;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }
        char *full = join_path(dir_path, ent->d_name);
        if (!full) {
            closedir(d);
            return 0;
        }
        struct stat st;
        if (lstat(full, &st) != 0) {
            free(full);
            continue;
        }
        free(full);
        if (*out_count == cap) {
            size_t new_cap = cap ? cap * 2 : 16;
            DirEntry *p = (DirEntry *)realloc(*out_list, new_cap * sizeof(DirEntry));
            if (!p) {
                closedir(d);
                return 0;
            }
            *out_list = p;
            cap = new_cap;
        }
        char *name = xstrdup(ent->d_name);
        if (!name) {
            closedir(d);
            return 0;
        }
        (*out_list)[*out_count].name = name;
        (*out_list)[*out_count].is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
        (*out_list)[*out_count].is_symlink = S_ISLNK(st.st_mode) ? 1 : 0;
        (*out_list)[*out_count].file_size = (size_t)(st.st_size > 0 ? st.st_size : 0);
        (*out_count)++;
    }
    closedir(d);
#endif

    if (*out_count > 1) {
        qsort(*out_list, *out_count, sizeof(DirEntry), cmp_dir_entry);
    }
    return 1;
}

static void free_dir_entries(DirEntry *list, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        free(list[i].name);
    }
    free(list);
}

static int matches_includes(const StrList *inc, const char *rel_path, const char *name) {
    if (inc->count == 0) {
        return 1;
    }
    for (size_t i = 0; i < inc->count; ++i) {
        const char *pat = inc->items[i];
        if (strchr(pat, '/')) {
            if (glob_match(pat, rel_path)) return 1;
        } else {
            if (glob_match(pat, name) || glob_match(pat, rel_path)) return 1;
        }
    }
    return 0;
}

typedef struct {
    const CtxConfig *cfg;
    IgnoreSet *ignores;
    const IgnoreSet *cli_ignores;
    const char *out_canon;
    size_t max_depth;
    WalkResult *res;
} WalkCtx;

static int is_output_file(const WalkCtx *wctx, const char *full_path) {
    if (!wctx->out_canon) {
        return 0;
    }
    char *c = canonicalize_path(full_path);
    if (!c) {
        return 0;
    }
    int same = strcmp(c, wctx->out_canon) == 0;
    free(c);
    return same;
}

static int load_file_node(WalkCtx *wctx, const char *full_path, const char *name,
                          const char *rel_path, size_t known_size, FsNode **out_node) {
    *out_node = NULL;
    if (wctx->cfg->max_file_size > 0 && known_size > wctx->cfg->max_file_size) {
        wctx->res->stats.files_oversized++;
        return 1;
    }

    char *raw = NULL;
    size_t raw_len = 0;
    if (!fs_read_file_all(full_path, &raw, &raw_len)) {
        wctx->res->stats.files_read_error++;
        return 1;
    }
    if (wctx->cfg->max_file_size > 0 && raw_len > wctx->cfg->max_file_size) {
        free(raw);
        wctx->res->stats.files_oversized++;
        return 1;
    }
    if (text_is_binary((const unsigned char *)raw, raw_len)) {
        free(raw);
        wctx->res->stats.files_binary++;
        return 1;
    }

    TextEncoding enc = text_detect_encoding((const unsigned char *)raw, raw_len);
    int transcoded = 0;

    if (enc == ENC_UTF8_BOM) {
        size_t bom = text_skip_utf8_bom((const unsigned char *)raw, raw_len);
        if (bom > 0) {
            memmove(raw, raw + bom, raw_len - bom + 1);
            raw_len -= bom;
        }
    } else if (enc == ENC_NON_UTF8) {
#ifdef _WIN32
        char *utf8 = NULL;
        size_t utf8_len = 0;
        if (try_ansi_to_utf8(raw, raw_len, &utf8, &utf8_len)) {
            free(raw);
            raw = utf8;
            raw_len = utf8_len;
            enc = ENC_UTF8;
            transcoded = 1;
            wctx->res->stats.files_transcoded++;
        } else {
            wctx->res->stats.files_non_utf8++;
        }
#else
        wctx->res->stats.files_non_utf8++;
#endif
    }

    FsNode *node = node_new(name, rel_path, 0);
    if (!node) {
        free(raw);
        return 0;
    }
    node->size = raw_len;
    node->lines = text_count_lines(raw, raw_len);
    node->tokens = text_estimate_tokens(raw, raw_len);
    node->encoding = enc;
    node->transcoded_ansi = transcoded;

    if ((wctx->cfg->flags & OPT_TREE_ONLY) || (wctx->cfg->flags & OPT_STATS_ONLY)) {
        free(raw);
        node->content = NULL;
    } else {
        node->content = raw;
    }

    wctx->res->stats.files_packed++;
    wctx->res->stats.total_bytes += node->size;
    wctx->res->stats.total_lines += node->lines;
    wctx->res->stats.total_tokens += node->tokens;

    if (!push_file_ref(wctx->res, node)) {
        node_free(node);
        return 0;
    }
    *out_node = node;
    return 1;
}

/*
 * Recursively traverses `dir_full`, pushing nested `.gitignore` rules onto the
 * rule stack and popping them upon return. Ignored directories and symlinks are
 * skipped before descending.
 */
static int walk_dir_rec(WalkCtx *wctx, const char *dir_full, const char *dir_rel,
                        FsNode *dir_node, size_t depth) {
    wctx->res->stats.dirs_visited++;
    size_t saved_rules = wctx->ignores->count;

    if (!(wctx->cfg->flags & OPT_NO_GITIGNORE)) {
        char *gi_path = join_path(dir_full, ".gitignore");
        if (gi_path) {
            char *gi_data = NULL;
            size_t gi_len = 0;
            if (fs_read_file_all(gi_path, &gi_data, &gi_len)) {
                ignore_load_buffer(wctx->ignores, dir_rel, gi_data, gi_len);
                free(gi_data);
            }
            free(gi_path);
        }
    }

    DirEntry *entries = NULL;
    size_t count = 0;
    if (!read_dir_entries(dir_full, &entries, &count)) {
        ignore_truncate(wctx->ignores, saved_rules);
        return 0;
    }

    int ok = 1;
    for (size_t i = 0; i < count && ok; ++i) {
        DirEntry *e = &entries[i];
        if (e->is_symlink) {
            continue;
        }
        int is_hidden = (e->name[0] == '.');
        if (is_hidden && !(wctx->cfg->flags & OPT_INCLUDE_HIDDEN)) {
            if (strcmp(e->name, ".gitignore") != 0 && strcmp(e->name, ".env.example") != 0) {
                wctx->res->stats.files_ignored++;
                continue;
            }
        }

        char *rel = join_path(dir_rel, e->name);
        char *full = join_path(dir_full, e->name);
        if (!rel || !full) {
            free(rel);
            free(full);
            ok = 0;
            break;
        }

        if (ignore_is_ignored(wctx->ignores, rel, e->is_dir) ||
            ignore_is_ignored(wctx->cli_ignores, rel, e->is_dir)) {
            wctx->res->stats.files_ignored++;
            free(rel);
            free(full);
            continue;
        }

        if (e->is_dir) {
            if (depth + 1 >= wctx->max_depth) {
                free(rel);
                free(full);
                continue;
            }
            FsNode *sub = node_new(e->name, rel, 1);
            if (!sub) {
                ok = 0;
            } else {
                ok = walk_dir_rec(wctx, full, rel, sub, depth + 1);
                if (ok && sub->child_count > 0) {
                    if (!node_add_child(dir_node, sub)) {
                        node_free(sub);
                        ok = 0;
                    }
                } else {
                    node_free(sub);
                }
            }
        } else {
            if (is_output_file(wctx, full)) {
                wctx->res->stats.files_ignored++;
            } else if (!matches_includes(&wctx->cfg->includes, rel, e->name)) {
                wctx->res->stats.files_ignored++;
            } else {
                FsNode *fnode = NULL;
                ok = load_file_node(wctx, full, e->name, rel, e->file_size, &fnode);
                if (ok && fnode) {
                    if (!node_add_child(dir_node, fnode)) {
                        node_free(fnode);
                        ok = 0;
                    }
                }
            }
        }

        free(rel);
        free(full);
    }

    free_dir_entries(entries, count);
    ignore_truncate(wctx->ignores, saved_rules);
    return ok;
}

static const char *path_basename(const char *p) {
    size_t len = strlen(p);
    while (len > 1 && (p[len - 1] == '/' || p[len - 1] == '\\')) {
        --len;
    }
    const char *last = p;
    for (size_t i = 0; i < len; ++i) {
        if (p[i] == '/' || p[i] == '\\') {
            last = p + i + 1;
        }
    }
    return *last ? last : p;
}

int fs_walk(const CtxConfig *cfg, WalkResult *res, char *err_buf, size_t err_cap) {
    memset(res, 0, sizeof(*res));

    int is_dir = 0;
    if (!fs_path_exists(cfg->root_path, &is_dir)) {
        snprintf(err_buf, err_cap, "path does not exist: '%s'", cfg->root_path);
        return 0;
    }

    IgnoreSet ignores;
    IgnoreSet cli_ignores;
    ignore_init(&ignores);
    ignore_init(&cli_ignores);
    if (!(cfg->flags & OPT_NO_DEFAULT_IGN)) {
        if (!ignore_add_defaults(&ignores)) {
            ignore_free(&ignores);
            ignore_free(&cli_ignores);
            snprintf(err_buf, err_cap, "out of memory initializing default ignores");
            return 0;
        }
    }
    for (size_t i = 0; i < cfg->extra_ignores.count; ++i) {
        if (!ignore_add_rule(&cli_ignores, "", cfg->extra_ignores.items[i])) {
            ignore_free(&ignores);
            ignore_free(&cli_ignores);
            snprintf(err_buf, err_cap, "out of memory adding ignore rule");
            return 0;
        }
    }

    size_t max_depth = FS_MAX_RECURSION_DEPTH;
    if (cfg->max_depth > 0 && cfg->max_depth < max_depth) {
        max_depth = cfg->max_depth;
    }

    char *out_canon = cfg->output_path ? canonicalize_path(cfg->output_path) : NULL;
    WalkCtx wctx;
    wctx.cfg = cfg;
    wctx.ignores = &ignores;
    wctx.cli_ignores = &cli_ignores;
    wctx.out_canon = out_canon;
    wctx.max_depth = max_depth;
    wctx.res = res;

    int ok = 1;
    if (!is_dir) {
        const char *base = path_basename(cfg->root_path);
        FsNode *fnode = NULL;
        ok = load_file_node(&wctx, cfg->root_path, base, base, 0, &fnode);
        res->root = fnode;
    } else {
        char *full_root = resolve_full_path(cfg->root_path);
        const char *root_label = full_root ? path_basename(full_root) : path_basename(cfg->root_path);
        res->root = node_new(root_label, "", 1);
        free(full_root);
        if (!res->root) {
            ok = 0;
        } else {
            ok = walk_dir_rec(&wctx, cfg->root_path, "", res->root, 0);
        }
    }

    free(out_canon);
    ignore_free(&cli_ignores);
    ignore_free(&ignores);

    if (!ok) {
        fs_walk_free(res);
        snprintf(err_buf, err_cap, "failed while scanning '%s'", cfg->root_path);
        return 0;
    }
    return 1;
}

void fs_walk_free(WalkResult *res) {
    node_free(res->root);
    free(res->files);
    memset(res, 0, sizeof(*res));
}
