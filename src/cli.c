#include "cli.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int strlist_push(StrList *list, const char *s) {
    if (list->count == list->cap) {
        size_t new_cap = list->cap ? list->cap * 2 : 8;
        char **p = (char **)realloc(list->items, new_cap * sizeof(char *));
        if (!p) {
            return 0;
        }
        list->items = p;
        list->cap = new_cap;
    }
    size_t len = strlen(s);
    char *dup = (char *)malloc(len + 1);
    if (!dup) {
        return 0;
    }
    memcpy(dup, s, len + 1);
    list->items[list->count++] = dup;
    return 1;
}

static void strlist_free(StrList *list) {
    for (size_t i = 0; i < list->count; ++i) {
        free(list->items[i]);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

void config_init(CtxConfig *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->root_path = ".";
    cfg->output_path = NULL;
    cfg->format = FMT_MARKDOWN;
    cfg->max_tokens = 0;
    cfg->max_file_size = 512u * 1024u;
    cfg->max_depth = 0;
    cfg->top_n = 8;
}

void config_free(CtxConfig *cfg) {
    strlist_free(&cfg->extra_ignores);
    strlist_free(&cfg->includes);
}

int cli_parse_size(const char *s, size_t *out) {
    if (!s || !*s || s[0] == '-' || isspace((unsigned char)s[0])) {
        return 0;
    }
    errno = 0;
    char *end = NULL;
    unsigned long long val = strtoull(s, &end, 10);
    if (errno == ERANGE || end == s) {
        return 0;
    }
    unsigned long long mult = 1;
    if (*end != '\0') {
        if (end[1] != '\0' && !(tolower((unsigned char)end[1]) == 'b' && end[2] == '\0')) {
            return 0;
        }
        switch (tolower((unsigned char)*end)) {
            case 'k': mult = 1024ull; break;
            case 'm': mult = 1024ull * 1024ull; break;
            case 'g': mult = 1024ull * 1024ull * 1024ull; break;
            default: return 0;
        }
    }
    if (val > (unsigned long long)SIZE_MAX / mult) {
        return 0;
    }
    *out = (size_t)(val * mult);
    return 1;
}

/* Parses decimal counts with optional k/m suffix (e.g. "32k" -> 32000). */
static int parse_count(const char *s, size_t *out) {
    if (!s || !*s || s[0] == '-' || isspace((unsigned char)s[0])) {
        return 0;
    }
    errno = 0;
    char *end = NULL;
    unsigned long long val = strtoull(s, &end, 10);
    if (errno == ERANGE || end == s) {
        return 0;
    }
    unsigned long long mult = 1;
    if (*end != '\0') {
        if (end[1] != '\0') {
            return 0;
        }
        switch (tolower((unsigned char)*end)) {
            case 'k': mult = 1000ull; break;
            case 'm': mult = 1000000ull; break;
            default: return 0;
        }
    }
    if (val > (unsigned long long)SIZE_MAX / mult) {
        return 0;
    }
    *out = (size_t)(val * mult);
    return 1;
}

static int need_value(int i, int argc, const char *opt, char *err, size_t cap) {
    if (i + 1 >= argc) {
        snprintf(err, cap, "missing value for option '%s'", opt);
        return 0;
    }
    return 1;
}

int cli_parse(int argc, char **argv, CtxConfig *cfg, char *err_buf, size_t err_cap) {
    int saw_path = 0;
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            cfg->flags |= OPT_SHOW_HELP;
            return 1;
        } else if (strcmp(arg, "-v") == 0 || strcmp(arg, "--version") == 0) {
            cfg->flags |= OPT_SHOW_VERSION;
            return 1;
        } else if (strcmp(arg, "-o") == 0 || strcmp(arg, "--output") == 0) {
            if (!need_value(i, argc, arg, err_buf, err_cap)) return 0;
            cfg->output_path = argv[++i];
        } else if (strcmp(arg, "-f") == 0 || strcmp(arg, "--format") == 0) {
            if (!need_value(i, argc, arg, err_buf, err_cap)) return 0;
            const char *v = argv[++i];
            if (strcmp(v, "md") == 0 || strcmp(v, "markdown") == 0) {
                cfg->format = FMT_MARKDOWN;
            } else if (strcmp(v, "xml") == 0) {
                cfg->format = FMT_XML;
            } else {
                snprintf(err_buf, err_cap, "unknown format '%s' (expected md or xml)", v);
                return 0;
            }
        } else if (strcmp(arg, "-i") == 0 || strcmp(arg, "--ignore") == 0) {
            if (!need_value(i, argc, arg, err_buf, err_cap)) return 0;
            if (!strlist_push(&cfg->extra_ignores, argv[++i])) {
                snprintf(err_buf, err_cap, "out of memory");
                return 0;
            }
        } else if (strcmp(arg, "-I") == 0 || strcmp(arg, "--include") == 0) {
            if (!need_value(i, argc, arg, err_buf, err_cap)) return 0;
            if (!strlist_push(&cfg->includes, argv[++i])) {
                snprintf(err_buf, err_cap, "out of memory");
                return 0;
            }
        } else if (strcmp(arg, "--max-tokens") == 0) {
            if (!need_value(i, argc, arg, err_buf, err_cap)) return 0;
            if (!parse_count(argv[++i], &cfg->max_tokens)) {
                snprintf(err_buf, err_cap, "invalid --max-tokens value '%s'", argv[i]);
                return 0;
            }
        } else if (strcmp(arg, "--max-file-size") == 0) {
            if (!need_value(i, argc, arg, err_buf, err_cap)) return 0;
            if (!cli_parse_size(argv[++i], &cfg->max_file_size)) {
                snprintf(err_buf, err_cap, "invalid --max-file-size value '%s'", argv[i]);
                return 0;
            }
        } else if (strcmp(arg, "--max-depth") == 0) {
            if (!need_value(i, argc, arg, err_buf, err_cap)) return 0;
            if (!parse_count(argv[++i], &cfg->max_depth)) {
                snprintf(err_buf, err_cap, "invalid --max-depth value '%s'", argv[i]);
                return 0;
            }
        } else if (strcmp(arg, "--top") == 0) {
            if (!need_value(i, argc, arg, err_buf, err_cap)) return 0;
            if (!parse_count(argv[++i], &cfg->top_n)) {
                snprintf(err_buf, err_cap, "invalid --top value '%s'", argv[i]);
                return 0;
            }
        } else if (strcmp(arg, "-n") == 0 || strcmp(arg, "--line-numbers") == 0) {
            cfg->flags |= OPT_LINE_NUMBERS;
        } else if (strcmp(arg, "-c") == 0 || strcmp(arg, "--copy") == 0) {
            cfg->flags |= OPT_COPY_CLIPBOARD;
        } else if (strcmp(arg, "--hidden") == 0) {
            cfg->flags |= OPT_INCLUDE_HIDDEN;
        } else if (strcmp(arg, "--no-gitignore") == 0) {
            cfg->flags |= OPT_NO_GITIGNORE;
        } else if (strcmp(arg, "--no-default-ignore") == 0) {
            cfg->flags |= OPT_NO_DEFAULT_IGN;
        } else if (strcmp(arg, "--tree-only") == 0) {
            cfg->flags |= OPT_TREE_ONLY;
        } else if (strcmp(arg, "--stats-only") == 0) {
            cfg->flags |= OPT_STATS_ONLY;
        } else if (strcmp(arg, "--no-color") == 0) {
            cfg->flags |= OPT_NO_COLOR;
        } else if (strcmp(arg, "--ascii") == 0) {
            cfg->flags |= OPT_ASCII_TREE;
        } else if (strcmp(arg, "-q") == 0 || strcmp(arg, "--quiet") == 0) {
            cfg->flags |= OPT_QUIET;
        } else if (arg[0] == '-' && arg[1] != '\0') {
            snprintf(err_buf, err_cap, "unknown option '%s' (run with --help)", arg);
            return 0;
        } else {
            if (saw_path) {
                snprintf(err_buf, err_cap, "unexpected extra argument '%s'", arg);
                return 0;
            }
            cfg->root_path = arg;
            saw_path = 1;
        }
    }
    return 1;
}

void cli_print_version(void) {
    printf("ctxpack %s\n", CTXPACK_VERSION);
}

void cli_print_help(void) {
    printf(
        "ctxpack %s - Fast, zero-dependency C11 CLI to pack codebases for LLMs\n"
        "\n"
        "Usage:\n"
        "  ctxpack [path] [options]\n"
        "\n"
        "Options:\n"
        "  -o, --output <file>        Write packed output to file (default: stdout)\n"
        "  -f, --format <md|xml>      Output format: md or xml (default: md)\n"
        "  -c, --copy                 Copy packed output to system clipboard\n"
        "  -n, --line-numbers         Prefix every line with line numbers\n"
        "  -i, --ignore <glob>        Ignore matching paths (repeatable)\n"
        "  -I, --include <glob>       Include only files matching glob (repeatable)\n"
        "      --max-tokens <N>       Estimated token budget cap, e.g. 32k (0 = unlimited)\n"
        "      --max-file-size <sz>   Max size per file, e.g. 512K, 2M (default: 512K)\n"
        "      --max-depth <N>        Max directory depth (0 = default cap 64)\n"
        "      --top <N>              Top N largest files in stats report (default: 8)\n"
        "      --hidden               Include hidden dotfiles/directories\n"
        "      --no-gitignore         Disable reading .gitignore files\n"
        "      --no-default-ignore    Disable built-in ignore patterns\n"
        "      --tree-only            Output directory tree only\n"
        "      --stats-only           Print estimated token stats only (no file payload)\n"
        "      --ascii                Use ASCII tree connectors instead of Unicode\n"
        "      --no-color             Disable ANSI colors in terminal summary\n"
        "  -q, --quiet                Suppress summary report on stderr\n"
        "  -h, --help                 Show this help message\n"
        "  -v, --version              Show version\n"
        "\n"
        "Note:\n"
        "  Token counts are heuristic estimates, not exact model-specific BPE counts.\n"
        "\n"
        "Examples:\n"
        "  ctxpack . -o context.md\n"
        "  ctxpack ./src -f xml -n --copy\n"
        "  ctxpack . -I \"*.c\" -I \"*.h\" --max-tokens 32k\n"
        "  ctxpack . --stats-only --top 10\n",
        CTXPACK_VERSION);
}
