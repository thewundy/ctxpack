#ifndef CTXPACK_GLOB_H
#define CTXPACK_GLOB_H

#include <stddef.h>
#include <stdint.h>

/* Bit flags describing a parsed .gitignore rule. */
#define IGN_NEGATED   (1u << 0)
#define IGN_DIR_ONLY  (1u << 1)
#define IGN_ANCHORED  (1u << 2)
#define IGN_HAS_SLASH (1u << 3)

typedef struct {
    char *base_dir; /* Relative directory where the .gitignore file resides ("" for root). */
    char *pattern;  /* Normalized forward-slash pattern without leading '!' or trailing '/'. */
    uint8_t flags;
} IgnoreRule;

typedef struct {
    IgnoreRule *rules;
    size_t count;
    size_t cap;
} IgnoreSet;

/*
 * Matches a forward-slash relative path against a glob pattern supporting:
 *   '*'  any characters within a single path segment
 *   '?'  any single character within a path segment
 *   '[...]' character classes (with optional '!' or '^' negation and ranges)
 *   '**' zero or more path segments
 * Uses bounded segment-level DP/iterative backtracking to avoid exponential blowup.
 */
int glob_match(const char *pattern, const char *text);

void ignore_init(IgnoreSet *set);
void ignore_free(IgnoreSet *set);

/* Pops nested directory rules back to `saved_count` when leaving recursion. */
void ignore_truncate(IgnoreSet *set, size_t saved_count);

int ignore_add_rule(IgnoreSet *set, const char *base_dir, const char *raw_line);
int ignore_add_defaults(IgnoreSet *set);
int ignore_load_buffer(IgnoreSet *set, const char *base_dir, const char *content, size_t len);
int ignore_is_ignored(const IgnoreSet *set, const char *rel_path, int is_dir);

#endif
