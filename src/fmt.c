#include "fmt.h"
#include "text.h"

#include <stdlib.h>
#include <string.h>

static int render_tree_rec(const FsNode *node, const char *prefix, int ascii, CtxBuf *out) {
    const char *branch_mid = ascii ? "|-- " : "\xE2\x94\x9C\xE2\x94\x80\xE2\x94\x80 ";
    const char *branch_end = ascii ? "\\-- " : "\xE2\x94\x94\xE2\x94\x80\xE2\x94\x80 ";
    const char *vert_pad   = ascii ? "|   " : "\xE2\x94\x82   ";
    const char *blank_pad  = "    ";

    for (size_t i = 0; i < node->child_count; ++i) {
        const FsNode *ch = node->children[i];
        int is_last = (i + 1 == node->child_count);
        if (!buf_puts(out, prefix)) return 0;
        if (!buf_puts(out, is_last ? branch_end : branch_mid)) return 0;
        if (!buf_puts(out, ch->name)) return 0;
        if (ch->is_dir) {
            if (!buf_putc(out, '/')) return 0;
        }
        if (!buf_putc(out, '\n')) return 0;

        if (ch->is_dir && ch->child_count > 0) {
            const char *pad = is_last ? blank_pad : vert_pad;
            size_t plen = strlen(prefix);
            size_t padlen = strlen(pad);
            char *next_prefix = (char *)malloc(plen + padlen + 1);
            if (!next_prefix) return 0;
            memcpy(next_prefix, prefix, plen);
            memcpy(next_prefix + plen, pad, padlen + 1);
            int ok = render_tree_rec(ch, next_prefix, ascii, out);
            free(next_prefix);
            if (!ok) return 0;
        }
    }
    return 1;
}

int fmt_render_tree(const FsNode *root, int ascii_mode, CtxBuf *out) {
    if (!root) {
        return 1;
    }
    if (!buf_puts(out, root->name)) return 0;
    if (root->is_dir) {
        if (!buf_putc(out, '/')) return 0;
    }
    if (!buf_putc(out, '\n')) return 0;
    if (root->is_dir) {
        return render_tree_rec(root, "", ascii_mode, out);
    }
    return 1;
}

static size_t longest_backtick_run(const char *s, size_t len) {
    size_t best = 0, cur = 0;
    for (size_t i = 0; i < len; ++i) {
        if (s[i] == '`') {
            ++cur;
            if (cur > best) best = cur;
        } else {
            cur = 0;
        }
    }
    return best;
}

static int append_xml_escaped(CtxBuf *out, const char *s, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        switch (s[i]) {
            case '&': if (!buf_puts(out, "&amp;")) return 0; break;
            case '<': if (!buf_puts(out, "&lt;")) return 0; break;
            case '>': if (!buf_puts(out, "&gt;")) return 0; break;
            case '"': if (!buf_puts(out, "&quot;")) return 0; break;
            default:  if (!buf_putc(out, s[i])) return 0; break;
        }
    }
    return 1;
}

static int append_body_content(CtxBuf *out, const char *content, size_t len,
                               int line_numbers, int xml_escape) {
    if (!line_numbers) {
        if (xml_escape) {
            return append_xml_escaped(out, content, len);
        }
        return buf_append(out, content, len);
    }

    size_t line_no = 1;
    size_t i = 0;
    while (i < len) {
        size_t start = i;
        while (i < len && content[i] != '\n') {
            ++i;
        }
        size_t seg_len = i - start;
        int has_nl = (i < len && content[i] == '\n');
        if (has_nl) {
            ++i;
        }
        if (seg_len > 0 && content[start + seg_len - 1] == '\r') {
            --seg_len;
        }
        if (!buf_printf(out, "%4zu | ", line_no++)) return 0;
        if (xml_escape) {
            if (!append_xml_escaped(out, content + start, seg_len)) return 0;
        } else {
            if (!buf_append(out, content + start, seg_len)) return 0;
        }
        if (has_nl) {
            if (!buf_putc(out, '\n')) return 0;
        }
    }
    return 1;
}

/*
 * Selects the longest prefix ending on a complete line boundary whose estimated
 * token count fits within `budget_tokens`. Never splits mid-line or mid-UTF-8 rune.
 */
static size_t cut_prefix_by_lines(const char *s, size_t len, size_t budget_tokens) {
    if (budget_tokens == 0 || len == 0) {
        return 0;
    }
    size_t used = 0;
    size_t cut = 0;
    size_t i = 0;
    while (i < len) {
        size_t start = i;
        while (i < len && s[i] != '\n') {
            ++i;
        }
        if (i < len && s[i] == '\n') {
            ++i;
        }
        size_t line_tokens = text_estimate_tokens(s + start, i - start);
        if (used + line_tokens > budget_tokens) {
            break;
        }
        used += line_tokens;
        cut = i;
    }
    return cut;
}

int fmt_build_output(const CtxConfig *cfg, WalkResult *res, CtxBuf *out) {
    int ascii = (cfg->flags & OPT_ASCII_TREE) != 0;
    int line_nums = (cfg->flags & OPT_LINE_NUMBERS) != 0;
    int tree_only = (cfg->flags & OPT_TREE_ONLY) != 0;

    CtxBuf tree;
    buf_init(&tree);
    if (!fmt_render_tree(res->root, ascii, &tree)) {
        buf_free(&tree);
        return 0;
    }

    if (tree_only) {
        int ok = buf_append(out, tree.data ? tree.data : "", tree.len);
        buf_free(&tree);
        return ok;
    }

    size_t budget = cfg->max_tokens;
    size_t used_tokens = text_estimate_tokens(tree.data ? tree.data : "", tree.len) + 32;
    size_t packed_now = 0;

    if (cfg->format == FMT_MARKDOWN) {
        if (!buf_printf(out, "# Repository Context: %s\n\n", res->root ? res->root->name : ".")) goto fail;
        if (!buf_puts(out, "## Directory Structure\n\n```text\n")) goto fail;
        if (!buf_append(out, tree.data ? tree.data : "", tree.len)) goto fail;
        if (!buf_puts(out, "```\n\n## Files\n\n")) goto fail;
    } else {
        if (!buf_puts(out, "<repository>\n<directory_structure>\n")) goto fail;
        if (!append_xml_escaped(out, tree.data ? tree.data : "", tree.len)) goto fail;
        if (!buf_puts(out, "</directory_structure>\n<files>\n")) goto fail;
    }

    for (size_t i = 0; i < res->file_count; ++i) {
        FsNode *f = res->files[i];
        const char *body = f->content ? f->content : "";
        size_t body_len = f->size;
        int truncated = 0;

        if (budget > 0) {
            if (used_tokens >= budget) {
                res->stats.files_budget_skipped += (res->file_count - i);
                break;
            }
            size_t rem = budget - used_tokens;
            if (f->tokens + 12 > rem) {
                if (rem <= 24) {
                    res->stats.files_budget_skipped += (res->file_count - i);
                    break;
                }
                size_t cut = cut_prefix_by_lines(body, body_len, rem - 16);
                if (cut == 0) {
                    res->stats.files_budget_skipped += (res->file_count - i);
                    break;
                }
                body_len = cut;
                truncated = 1;
                f->truncated = 1;
                res->stats.files_truncated++;
                used_tokens = budget;
            } else {
                used_tokens += f->tokens + 12;
            }
        }

        const char *lang = text_detect_lang(f->name);
        if (cfg->format == FMT_MARKDOWN) {
            size_t ticks = longest_backtick_run(body, body_len);
            size_t fence_len = ticks >= 3 ? ticks + 1 : 3;
            if (!buf_printf(out, "### `%s`%s\n\n",
                            f->rel_path,
                            f->encoding == ENC_NON_UTF8 ? " [non-UTF-8]" : "")) goto fail;
            for (size_t k = 0; k < fence_len; ++k) {
                if (!buf_putc(out, '`')) goto fail;
            }
            if (!buf_puts(out, lang)) goto fail;
            if (!buf_putc(out, '\n')) goto fail;
            if (!append_body_content(out, body, body_len, line_nums, 0)) goto fail;
            if (body_len > 0 && body[body_len - 1] != '\n') {
                if (!buf_putc(out, '\n')) goto fail;
            }
            if (truncated) {
                if (!buf_puts(out, "[... truncated by line to fit --max-tokens budget ...]\n")) goto fail;
            }
            for (size_t k = 0; k < fence_len; ++k) {
                if (!buf_putc(out, '`')) goto fail;
            }
            if (!buf_puts(out, "\n\n")) goto fail;
        } else {
            if (!buf_puts(out, "<file path=\"")) goto fail;
            if (!append_xml_escaped(out, f->rel_path, strlen(f->rel_path))) goto fail;
            if (!buf_printf(out, "\" est_tokens=\"%zu\"%s%s>\n",
                            f->tokens,
                            f->encoding == ENC_NON_UTF8 ? " encoding=\"non-utf8\"" : "",
                            truncated ? " truncated=\"true\"" : "")) goto fail;
            if (!append_body_content(out, body, body_len, line_nums, 1)) goto fail;
            if (body_len > 0 && body[body_len - 1] != '\n') {
                if (!buf_putc(out, '\n')) goto fail;
            }
            if (truncated) {
                if (!buf_puts(out, "[... truncated by line to fit --max-tokens budget ...]\n")) goto fail;
            }
            if (!buf_puts(out, "</file>\n")) goto fail;
        }
        ++packed_now;

        if (truncated && budget > 0) {
            res->stats.files_budget_skipped += (res->file_count - i - 1);
            break;
        }
    }

    if (cfg->format == FMT_XML) {
        if (!buf_puts(out, "</files>\n</repository>\n")) goto fail;
    }

    if (budget > 0) {
        res->stats.files_packed = packed_now;
    }

    buf_free(&tree);
    return !out->oom;

fail:
    buf_free(&tree);
    return 0;
}
