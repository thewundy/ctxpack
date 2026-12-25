#include "stats.h"
#include "text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void format_bytes(size_t b, char *buf, size_t cap) {
    if (b >= 1024u * 1024u) {
        snprintf(buf, cap, "%.2f MB", (double)b / (1024.0 * 1024.0));
    } else if (b >= 1024u) {
        snprintf(buf, cap, "%.1f KB", (double)b / 1024.0);
    } else {
        snprintf(buf, cap, "%zu B", b);
    }
}

static int cmp_file_tokens_desc(const void *a, const void *b) {
    const FsNode *fa = *(const FsNode *const *)a;
    const FsNode *fb = *(const FsNode *const *)b;
    if (fb->tokens > fa->tokens) return 1;
    if (fb->tokens < fa->tokens) return -1;
    return strcmp(fa->rel_path, fb->rel_path);
}

typedef struct {
    const char *label;
    size_t files;
    size_t tokens;
} LangStat;

static int cmp_lang_desc(const void *a, const void *b) {
    const LangStat *la = (const LangStat *)a;
    const LangStat *lb = (const LangStat *)b;
    if (lb->tokens > la->tokens) return 1;
    if (lb->tokens < la->tokens) return -1;
    return strcmp(la->label, lb->label);
}

static void print_bar(FILE *fp, double ratio, int width, int ascii,
                      const char *c_fill, const char *c_empty, const char *c_rst) {
    int filled = (int)(ratio * width + 0.5);
    if (filled < 0) filled = 0;
    if (filled > width) filled = width;
    if (filled == 0 && ratio > 0.0) filled = 1;

    fputs(c_fill, fp);
    for (int i = 0; i < filled; ++i) {
        fputs(ascii ? "#" : "\xE2\x96\x88", fp);
    }
    fputs(c_empty, fp);
    for (int i = filled; i < width; ++i) {
        fputs(ascii ? "-" : "\xE2\x96\x91", fp);
    }
    fputs(c_rst, fp);
}

void stats_print_report(const CtxConfig *cfg, const WalkResult *res,
                        double elapsed_ms, size_t output_bytes,
                        int copied_clip, int use_color) {
    FILE *fp = stderr;
    int ascii = (cfg->flags & OPT_ASCII_TREE) != 0;

    const char *c_bold  = use_color ? "\x1b[1m"  : "";
    const char *c_cyan  = use_color ? "\x1b[36m" : "";
    const char *c_green = use_color ? "\x1b[32m" : "";
    const char *c_yel   = use_color ? "\x1b[33m" : "";
    const char *c_dim   = use_color ? "\x1b[90m" : "";
    const char *c_rst   = use_color ? "\x1b[0m"  : "";

    char raw_sz[32], out_sz[32];
    format_bytes(res->stats.total_bytes, raw_sz, sizeof(raw_sz));
    format_bytes(output_bytes, out_sz, sizeof(out_sz));

    fprintf(fp, "\n%s%sctxpack %s%s %s(%.2f ms)%s\n",
            c_bold, c_cyan, CTXPACK_VERSION, c_rst, c_dim, elapsed_ms, c_rst);

    fprintf(fp, "  Files   : %s%zu%s packed", c_green, res->stats.files_packed, c_rst);
    if (res->stats.files_ignored || res->stats.files_binary ||
        res->stats.files_oversized || res->stats.files_budget_skipped) {
        fprintf(fp, " %s(skipped: %zu ignored, %zu binary, %zu oversized",
                c_dim, res->stats.files_ignored, res->stats.files_binary,
                res->stats.files_oversized);
        if (res->stats.files_budget_skipped) {
            fprintf(fp, ", %zu over-budget", res->stats.files_budget_skipped);
        }
        fprintf(fp, ")%s", c_rst);
    }
    fprintf(fp, "\n");

    if (res->stats.files_transcoded || res->stats.files_non_utf8) {
        fprintf(fp, "  Encoding: ");
        if (res->stats.files_transcoded) {
            fprintf(fp, "%zu ANSI->UTF-8", res->stats.files_transcoded);
            if (res->stats.files_non_utf8) fprintf(fp, ", ");
        }
        if (res->stats.files_non_utf8) {
            fprintf(fp, "%zu [non-UTF-8] raw", res->stats.files_non_utf8);
        }
        fprintf(fp, "\n");
    }

    fprintf(fp, "  Volume  : %zu lines, %s raw", res->stats.total_lines, raw_sz);
    if (output_bytes > 0) {
        fprintf(fp, " -> %s packed", out_sz);
    }
    fprintf(fp, "\n");

    fprintf(fp, "  Tokens  : %s~%zu%s %s(estimated, heuristic", c_yel, res->stats.total_tokens, c_rst, c_dim);
    if (cfg->max_tokens > 0) {
        fprintf(fp, "; budget: %zu", cfg->max_tokens);
    }
    fprintf(fp, ")%s\n", c_rst);

    if (cfg->output_path) {
        fprintf(fp, "  Output  : %s\n", cfg->output_path);
    }
    if (copied_clip) {
        fprintf(fp, "  Clip    : %sCopied to clipboard%s\n", c_green, c_rst);
    }

    if (res->file_count > 0 && cfg->top_n > 0) {
        FsNode **sorted = (FsNode **)malloc(res->file_count * sizeof(FsNode *));
        if (sorted) {
            memcpy(sorted, res->files, res->file_count * sizeof(FsNode *));
            qsort(sorted, res->file_count, sizeof(FsNode *), cmp_file_tokens_desc);

            size_t show = res->file_count < cfg->top_n ? res->file_count : cfg->top_n;
            size_t denom = res->stats.total_tokens ? res->stats.total_tokens : 1;

            fprintf(fp, "\n%sTop %zu files by estimated tokens:%s\n", c_bold, show, c_rst);
            for (size_t i = 0; i < show; ++i) {
                double pct = (double)sorted[i]->tokens * 100.0 / (double)denom;
                double ratio = (double)sorted[i]->tokens / (double)(sorted[0]->tokens ? sorted[0]->tokens : 1);
                fprintf(fp, "  ");
                print_bar(fp, ratio, 16, ascii, c_cyan, c_dim, c_rst);
                fprintf(fp, " %6zu %s(%4.1f%%)%s  %s%s%s\n",
                        sorted[i]->tokens, c_dim, pct, c_rst,
                        sorted[i]->rel_path,
                        sorted[i]->encoding == ENC_NON_UTF8 ? " [non-UTF-8]" : "",
                        sorted[i]->truncated ? " [truncated]" : "");
            }
            free(sorted);
        }

        LangStat *langs = (LangStat *)calloc(res->file_count, sizeof(LangStat));
        if (langs) {
            size_t lcount = 0;
            for (size_t i = 0; i < res->file_count; ++i) {
                const char *lbl = text_detect_ext_label(res->files[i]->name);
                size_t j = 0;
                for (; j < lcount; ++j) {
                    if (strcmp(langs[j].label, lbl) == 0) break;
                }
                if (j == lcount) {
                    langs[lcount].label = lbl;
                    langs[lcount].files = 0;
                    langs[lcount].tokens = 0;
                    ++lcount;
                }
                langs[j].files++;
                langs[j].tokens += res->files[i]->tokens;
            }
            qsort(langs, lcount, sizeof(LangStat), cmp_lang_desc);
            size_t show_l = lcount < 6 ? lcount : 6;
            size_t denom = res->stats.total_tokens ? res->stats.total_tokens : 1;
            fprintf(fp, "\n%sBy language (estimated tokens):%s\n", c_bold, c_rst);
            for (size_t i = 0; i < show_l; ++i) {
                double pct = (double)langs[i].tokens * 100.0 / (double)denom;
                fprintf(fp, "  %-12s %3zu files  %6zu est. tokens %s(%4.1f%%)%s\n",
                        langs[i].label, langs[i].files, langs[i].tokens,
                        c_dim, pct, c_rst);
            }
            free(langs);
        }
    }
}
