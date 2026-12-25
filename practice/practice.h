#ifndef CTXPACK_PRACTICE_H
#define CTXPACK_PRACTICE_H

#include <stddef.h>

/* Read-only tree node used by Exercise 01 (tree rendering). */
typedef struct PNode {
    const char *name;
    int is_dir;
    const struct PNode *const *children;
    size_t child_count;
} PNode;

/*
 * Exercise 01: Render `root` and its descendants as an ASCII tree into `out[0..cap-1]`.
 * Rules:
 *   - Directories end with '/', files do not.
 *   - Non-last child uses "|-- " and passes "|   " prefix to children.
 *   - Last child uses     "\-- " and passes "    " prefix to children.
 *   - Every line ends with '\n'; output is always NUL-terminated on success.
 * Returns number of bytes written (excluding '\0'), or -1 on invalid args / insufficient `cap`.
 */
int practice_render_tree(const PNode *root, char *out, size_t cap);

/*
 * Exercise 02: Match a forward-slash relative path `text` against glob `pattern`.
 * Rules:
 *   - '*'  matches 0+ chars except '/'.
 *   - '?'  matches any single char except '/'.
 *   - '**' as a full path segment matches 0+ path segments (e.g. "a/ ** /b" matches "a/b" & "a/x/y/b").
 * Returns 1 if matched, 0 otherwise.
 */
int practice_glob_match(const char *pattern, const char *text);

/*
 * Exercise 03: Validate strict UTF-8 bytes in `buf[0..len-1]` using bitmasks and shifts.
 * Rules:
 *   - Support 1-byte (0xxxxxxx), 2-byte (110xxxxx 10xxxxxx),
 *     3-byte (1110xxxx 10xxxxxx 10xxxxxx), 4-byte (11110xxx 10xxxxxx x3).
 *   - Reject overlong encodings (<0x80, <0x800, <0x10000), UTF-16 surrogates (0xD800..0xDFFF),
 *     codepoints > 0x10FFFF, stray continuation bytes, and truncated trailing sequences.
 *   - If valid and `out_codepoints != NULL`, store total decoded Unicode codepoints.
 * Returns 1 if valid UTF-8, 0 otherwise.
 */
int practice_utf8_validate(const unsigned char *buf, size_t len, size_t *out_codepoints);

#endif
