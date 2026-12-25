#include "glob.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *ptr;
    size_t len;
    int is_globstar;
} PathSeg;

static char *xstrndup(const char *s, size_t n) {
    char *p = (char *)malloc(n + 1);
    if (!p) {
        return NULL;
    }
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static int match_char_class(const char *p, size_t plen, size_t *consumed, char c) {
    size_t i = 1;
    if (i >= plen) {
        return 0;
    }
    int negate = 0;
    if (p[i] == '!' || p[i] == '^') {
        negate = 1;
        ++i;
    }
    int matched = 0;
    int first = 1;
    while (i < plen) {
        if (p[i] == ']' && !first) {
            *consumed = i + 1;
            return negate ? !matched : matched;
        }
        first = 0;
        if (i + 2 < plen && p[i + 1] == '-' && p[i + 2] != ']') {
            unsigned char lo = (unsigned char)p[i];
            unsigned char hi = (unsigned char)p[i + 2];
            unsigned char uc = (unsigned char)c;
            if (uc >= lo && uc <= hi) {
                matched = 1;
            }
            i += 3;
        } else {
            if (p[i] == c) {
                matched = 1;
            }
            ++i;
        }
    }
    return 0;
}

/*
 * Iterative single-backtrack segment matcher (O(plen * tlen) worst case).
 * Consecutive '*' characters are collapsed on the fly so pathological patterns
 * like "a*a*a*...*b" never trigger exponential backtracking.
 */
static int match_segment(const char *p, size_t plen, const char *t, size_t tlen) {
    size_t pi = 0, ti = 0;
    size_t star_p = (size_t)-1, star_t = 0;

    while (ti < tlen) {
        if (pi < plen && p[pi] == '*') {
            while (pi < plen && p[pi] == '*') {
                ++pi;
            }
            star_p = pi;
            star_t = ti;
        } else if (pi < plen && p[pi] == '?') {
            ++pi;
            ++ti;
        } else if (pi < plen && p[pi] == '[') {
            size_t step = 0;
            if (match_char_class(p + pi, plen - pi, &step, t[ti])) {
                pi += step;
                ++ti;
            } else if (star_p != (size_t)-1) {
                pi = star_p;
                ti = ++star_t;
            } else {
                return 0;
            }
        } else if (pi < plen && p[pi] == '\\' && pi + 1 < plen) {
            if (p[pi + 1] == t[ti]) {
                pi += 2;
                ++ti;
            } else if (star_p != (size_t)-1) {
                pi = star_p;
                ti = ++star_t;
            } else {
                return 0;
            }
        } else if (pi < plen && p[pi] == t[ti]) {
            ++pi;
            ++ti;
        } else if (star_p != (size_t)-1) {
            pi = star_p;
            ti = ++star_t;
        } else {
            return 0;
        }
    }
    while (pi < plen && p[pi] == '*') {
        ++pi;
    }
    return pi == plen;
}

/* Splits a slash-separated path into segments; optionally collapses consecutive "**". */
static size_t split_segments(const char *s, int collapse_globstar,
                             PathSeg *buf, size_t cap, PathSeg **heap_out) {
    size_t count = 0;
    PathSeg *cur = buf;
    size_t cur_cap = cap;
    *heap_out = NULL;

    const char *p = s;
    while (*p) {
        while (*p == '/') ++p;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != '/') ++p;
        size_t len = (size_t)(p - start);
        int is_gs = (len == 2 && start[0] == '*' && start[1] == '*');
        if (collapse_globstar && is_gs && count > 0 && cur[count - 1].is_globstar) {
            continue;
        }
        if (count == cur_cap) {
            size_t new_cap = cur_cap * 2;
            PathSeg *next = (PathSeg *)malloc(new_cap * sizeof(PathSeg));
            if (!next) {
                free(*heap_out);
                *heap_out = NULL;
                return (size_t)-1;
            }
            memcpy(next, cur, count * sizeof(PathSeg));
            free(*heap_out);
            *heap_out = next;
            cur = next;
            cur_cap = new_cap;
        }
        cur[count].ptr = start;
        cur[count].len = len;
        cur[count].is_globstar = is_gs;
        ++count;
    }
    return count;
}

/*
 * Segment-level matcher using iterative backtracking on "**" segments.
 * Guaranteed O(np * nt * avg_seg_match) worst-case time without recursion blowup.
 */
int glob_match(const char *pattern, const char *text) {
    if (!pattern || !text) {
        return 0;
    }

    PathSeg p_stack[64], t_stack[64];
    PathSeg *p_heap = NULL, *t_heap = NULL;

    size_t np = split_segments(pattern, 1, p_stack, 64, &p_heap);
    if (np == (size_t)-1) {
        return 0;
    }
    size_t nt = split_segments(text, 0, t_stack, 64, &t_heap);
    if (nt == (size_t)-1) {
        free(p_heap);
        return 0;
    }

    const PathSeg *ps = p_heap ? p_heap : p_stack;
    const PathSeg *ts = t_heap ? t_heap : t_stack;

    size_t pi = 0, ti = 0;
    size_t gs_p = (size_t)-1, gs_t = 0;

    while (ti < nt) {
        if (pi < np && ps[pi].is_globstar) {
            gs_p = ++pi;
            gs_t = ti;
        } else if (pi < np && match_segment(ps[pi].ptr, ps[pi].len, ts[ti].ptr, ts[ti].len)) {
            ++pi;
            ++ti;
        } else if (gs_p != (size_t)-1) {
            pi = gs_p;
            ti = ++gs_t;
        } else {
            free(p_heap);
            free(t_heap);
            return 0;
        }
    }
    while (pi < np && ps[pi].is_globstar) {
        ++pi;
    }

    int matched = (pi == np);
    free(p_heap);
    free(t_heap);
    return matched;
}

void ignore_init(IgnoreSet *set) {
    set->rules = NULL;
    set->count = 0;
    set->cap = 0;
}

void ignore_truncate(IgnoreSet *set, size_t saved_count) {
    while (set->count > saved_count) {
        --set->count;
        free(set->rules[set->count].base_dir);
        free(set->rules[set->count].pattern);
    }
}

void ignore_free(IgnoreSet *set) {
    ignore_truncate(set, 0);
    free(set->rules);
    set->rules = NULL;
    set->cap = 0;
}

int ignore_add_rule(IgnoreSet *set, const char *base_dir, const char *raw_line) {
    if (!raw_line) {
        return 1;
    }
    size_t len = strlen(raw_line);
    while (len > 0 && (raw_line[len - 1] == '\r' || raw_line[len - 1] == '\n')) {
        --len;
    }
    while (len > 0 && (raw_line[len - 1] == ' ' || raw_line[len - 1] == '\t')) {
        if (len >= 2 && raw_line[len - 2] == '\\') {
            break;
        }
        --len;
    }
    if (len == 0 || raw_line[0] == '#') {
        return 1;
    }

    size_t start = 0;
    uint8_t flags = 0;
    if (raw_line[0] == '!') {
        flags |= IGN_NEGATED;
        start = 1;
    } else if (raw_line[0] == '\\' && len > 1 && (raw_line[1] == '#' || raw_line[1] == '!')) {
        start = 1;
    }
    if (start >= len) {
        return 1;
    }

    size_t end = len;
    if (raw_line[end - 1] == '/') {
        flags |= IGN_DIR_ONLY;
        while (end > start && raw_line[end - 1] == '/') {
            --end;
        }
    }
    if (start >= end) {
        return 1;
    }

    if (raw_line[start] == '/') {
        flags |= IGN_ANCHORED | IGN_HAS_SLASH;
        ++start;
    }
    if (start >= end) {
        return 1;
    }

    for (size_t i = start; i < end; ++i) {
        if (raw_line[i] == '/') {
            flags |= IGN_HAS_SLASH;
            break;
        }
    }

    if (set->count == set->cap) {
        size_t new_cap = set->cap ? set->cap * 2 : 32;
        IgnoreRule *p = (IgnoreRule *)realloc(set->rules, new_cap * sizeof(IgnoreRule));
        if (!p) {
            return 0;
        }
        set->rules = p;
        set->cap = new_cap;
    }

    const char *bd = base_dir ? base_dir : "";
    char *bd_copy = xstrndup(bd, strlen(bd));
    char *pat_copy = xstrndup(raw_line + start, end - start);
    if (!bd_copy || !pat_copy) {
        free(bd_copy);
        free(pat_copy);
        return 0;
    }

    set->rules[set->count].base_dir = bd_copy;
    set->rules[set->count].pattern = pat_copy;
    set->rules[set->count].flags = flags;
    set->count++;
    return 1;
}

int ignore_load_buffer(IgnoreSet *set, const char *base_dir, const char *content, size_t len) {
    size_t i = 0;
    if (len >= 3 && (unsigned char)content[0] == 0xEF &&
        (unsigned char)content[1] == 0xBB && (unsigned char)content[2] == 0xBF) {
        i = 3;
    }
    while (i < len) {
        size_t start = i;
        while (i < len && content[i] != '\n') {
            ++i;
        }
        char *line = xstrndup(content + start, i - start);
        if (!line) {
            return 0;
        }
        int ok = ignore_add_rule(set, base_dir, line);
        free(line);
        if (!ok) {
            return 0;
        }
        if (i < len && content[i] == '\n') {
            ++i;
        }
    }
    return 1;
}

int ignore_add_defaults(IgnoreSet *set) {
    static const char *const defaults[] = {
        ".git/", ".svn/", ".hg/",
        "node_modules/", "__pycache__/", ".venv/", "venv/",
        "dist/", "build/", "target/", "out/",
        ".idea/", ".vs/", ".cache/",
        "*.exe", "*.dll", "*.so", "*.dylib",
        "*.o", "*.obj", "*.a", "*.lib", "*.pdb",
        "*.class", "*.pyc", "*.pyo",
        "*.zip", "*.tar", "*.gz", "*.7z", "*.rar",
        "*.png", "*.jpg", "*.jpeg", "*.gif", "*.webp", "*.ico", "*.pdf",
        "*.mp3", "*.mp4", "*.wav", "*.woff", "*.woff2", "*.ttf", "*.otf",
        "package-lock.json", "yarn.lock", "pnpm-lock.yaml", "Cargo.lock", "poetry.lock",
        ".DS_Store", "Thumbs.db",
        ".env", ".env.*", "!.env.example", "!.env.sample"
    };
    size_t n = sizeof(defaults) / sizeof(defaults[0]);
    for (size_t i = 0; i < n; ++i) {
        if (!ignore_add_rule(set, "", defaults[i])) {
            return 0;
        }
    }
    return 1;
}

static int rule_matches(const IgnoreRule *r, const char *rel_path, int is_dir) {
    if ((r->flags & IGN_DIR_ONLY) && !is_dir) {
        return 0;
    }

    const char *sub = rel_path;
    if (r->base_dir[0] != '\0') {
        size_t blen = strlen(r->base_dir);
        if (strncmp(rel_path, r->base_dir, blen) != 0 || rel_path[blen] != '/') {
            return 0;
        }
        sub = rel_path + blen + 1;
    }

    if (r->flags & IGN_HAS_SLASH) {
        return glob_match(r->pattern, sub);
    }

    const char *slash = strrchr(sub, '/');
    const char *base = slash ? (slash + 1) : sub;
    if (glob_match(r->pattern, base)) {
        return 1;
    }
    return glob_match(r->pattern, sub);
}

int ignore_is_ignored(const IgnoreSet *set, const char *rel_path, int is_dir) {
    int ignored = 0;
    for (size_t i = 0; i < set->count; ++i) {
        if (rule_matches(&set->rules[i], rel_path, is_dir)) {
            ignored = (set->rules[i].flags & IGN_NEGATED) ? 0 : 1;
        }
    }
    return ignored;
}
