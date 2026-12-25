#ifndef CTXPACK_FS_H
#define CTXPACK_FS_H

#include "cli.h"
#include "glob.h"
#include "text.h"

#include <stddef.h>

/* Hard upper bound on directory recursion depth to guard the call stack. */
#define FS_MAX_RECURSION_DEPTH 64u

typedef struct {
    int stderr_is_tty;
    unsigned int prev_out_cp;
    unsigned int prev_in_cp;
    unsigned long prev_err_mode;
    int saved_err_mode;
} ConsoleState;

typedef struct FsNode {
    char *name;
    char *rel_path;
    int is_dir;
    char *content;
    size_t size;
    size_t lines;
    size_t tokens;
    TextEncoding encoding;
    int transcoded_ansi;
    int truncated;
    struct FsNode **children;
    size_t child_count;
    size_t child_cap;
} FsNode;

typedef struct {
    size_t files_packed;
    size_t files_ignored;
    size_t files_binary;
    size_t files_oversized;
    size_t files_budget_skipped;
    size_t files_truncated;
    size_t files_non_utf8;
    size_t files_transcoded;
    size_t files_read_error;
    size_t dirs_visited;
    size_t total_bytes;
    size_t total_lines;
    size_t total_tokens;
} WalkStats;

typedef struct {
    FsNode *root;
    FsNode **files;
    size_t file_count;
    size_t file_cap;
    WalkStats stats;
} WalkResult;

/* Configures UTF-8 console output on Windows and saves state for restoration. */
void fs_init_console(ConsoleState *st);
void fs_restore_console(const ConsoleState *st);

double fs_now_ms(void);

/* On Windows, retrieves UTF-8 argv via CommandLineToArgvW; no-op on POSIX. */
int fs_get_utf8_args(int *argc, char ***argv);
void fs_free_utf8_args(int argc, char **argv);

int fs_read_file_all(const char *path, char **out_data, size_t *out_len);
int fs_write_file_all(const char *path, const char *data, size_t len);
int fs_path_exists(const char *path, int *is_dir);

/* Recursively scans `cfg->root_path` into `res`. Caller must free with `fs_walk_free`. */
int fs_walk(const CtxConfig *cfg, WalkResult *res, char *err_buf, size_t err_cap);
void fs_walk_free(WalkResult *res);

#endif
