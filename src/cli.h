#ifndef CTXPACK_CLI_H
#define CTXPACK_CLI_H

#include <stddef.h>
#include <stdint.h>

#define CTXPACK_VERSION "0.1.0"

/* Bitmask option flags packed into CtxConfig.flags. */
#define OPT_LINE_NUMBERS    (1u << 0)
#define OPT_COPY_CLIPBOARD  (1u << 1)
#define OPT_INCLUDE_HIDDEN  (1u << 2)
#define OPT_NO_GITIGNORE    (1u << 3)
#define OPT_NO_DEFAULT_IGN  (1u << 4)
#define OPT_TREE_ONLY       (1u << 5)
#define OPT_NO_COLOR        (1u << 6)
#define OPT_ASCII_TREE      (1u << 7)
#define OPT_QUIET           (1u << 8)
#define OPT_SHOW_HELP       (1u << 9)
#define OPT_SHOW_VERSION    (1u << 10)
#define OPT_STATS_ONLY      (1u << 11)

typedef enum {
    FMT_MARKDOWN = 0,
    FMT_XML      = 1
} OutputFormat;

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} StrList;

typedef struct {
    const char *root_path;
    const char *output_path;
    OutputFormat format;
    uint32_t flags;
    size_t max_tokens;
    size_t max_file_size;
    size_t max_depth;
    size_t top_n;
    StrList extra_ignores;
    StrList includes;
} CtxConfig;

void config_init(CtxConfig *cfg);
void config_free(CtxConfig *cfg);

/* Parses CLI arguments into `cfg`. Returns 1 on success, 0 on error with `err_buf` filled. */
int cli_parse(int argc, char **argv, CtxConfig *cfg, char *err_buf, size_t err_cap);

/* Parses byte sizes with optional K/M/G binary suffix (e.g. "512K", "2M"). */
int cli_parse_size(const char *s, size_t *out);

void cli_print_help(void);
void cli_print_version(void);

#endif
