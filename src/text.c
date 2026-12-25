#include "text.h"

#include <ctype.h>
#include <stdint.h>
#include <string.h>

/*
 * Decodes one UTF-8 sequence starting at `s` with `avail` remaining bytes.
 * Returns 1 on valid codepoint, 0 on malformed/overlong/surrogate/truncated.
 */
static int decode_utf8(const unsigned char *s, size_t avail, uint32_t *cp, size_t *step) {
    unsigned char b0 = s[0];
    if ((b0 & 0x80u) == 0u) {
        *cp = b0;
        *step = 1;
        return 1;
    }
    if ((b0 & 0xE0u) == 0xC0u) {
        if (avail < 2) return 0;
        unsigned char b1 = s[1];
        if ((b1 & 0xC0u) != 0x80u) return 0;
        uint32_t v = ((uint32_t)(b0 & 0x1Fu) << 6) | (uint32_t)(b1 & 0x3Fu);
        if (v < 0x80u) return 0;
        *cp = v;
        *step = 2;
        return 1;
    }
    if ((b0 & 0xF0u) == 0xE0u) {
        if (avail < 3) return 0;
        unsigned char b1 = s[1], b2 = s[2];
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return 0;
        uint32_t v = ((uint32_t)(b0 & 0x0Fu) << 12) |
                     ((uint32_t)(b1 & 0x3Fu) << 6) |
                     (uint32_t)(b2 & 0x3Fu);
        if (v < 0x800u || (v >= 0xD800u && v <= 0xDFFFu)) return 0;
        *cp = v;
        *step = 3;
        return 1;
    }
    if ((b0 & 0xF8u) == 0xF0u) {
        if (avail < 4) return 0;
        unsigned char b1 = s[1], b2 = s[2], b3 = s[3];
        if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return 0;
        uint32_t v = ((uint32_t)(b0 & 0x07u) << 18) |
                     ((uint32_t)(b1 & 0x3Fu) << 12) |
                     ((uint32_t)(b2 & 0x3Fu) << 6) |
                     (uint32_t)(b3 & 0x3Fu);
        if (v < 0x10000u || v > 0x10FFFFu) return 0;
        *cp = v;
        *step = 4;
        return 1;
    }
    return 0;
}

int text_is_binary(const unsigned char *data, size_t len) {
    if (!data || len == 0) {
        return 0;
    }
    size_t sample = len < 8192u ? len : 8192u;
    size_t ctrl = 0;

    for (size_t i = 0; i < sample; ++i) {
        unsigned char c = data[i];
        if (c == 0x00u) {
            return 1;
        }
        if ((c < 0x20u && c != '\t' && c != '\n' && c != '\r' &&
             c != '\f' && c != '\v' && c != 0x1Bu) || c == 0x7Fu) {
            ++ctrl;
        }
    }
    return (ctrl * 20u > sample) ? 1 : 0;
}

size_t text_skip_utf8_bom(const unsigned char *data, size_t len) {
    if (data && len >= 3 && data[0] == 0xEFu && data[1] == 0xBBu && data[2] == 0xBFu) {
        return 3;
    }
    return 0;
}

TextEncoding text_detect_encoding(const unsigned char *data, size_t len) {
    if (!data || len == 0) {
        return ENC_UTF8;
    }
    size_t bom = text_skip_utf8_bom(data, len);
    size_t i = bom;
    while (i < len) {
        uint32_t cp = 0;
        size_t step = 0;
        if (!decode_utf8(data + i, len - i, &cp, &step)) {
            return ENC_NON_UTF8;
        }
        i += step;
    }
    return bom > 0 ? ENC_UTF8_BOM : ENC_UTF8;
}

size_t text_count_lines(const char *data, size_t len) {
    if (!data || len == 0) {
        return 0;
    }
    size_t lines = 0;
    for (size_t i = 0; i < len; ++i) {
        if (data[i] == '\n') {
            ++lines;
        }
    }
    if (data[len - 1] != '\n') {
        ++lines;
    }
    return lines;
}

size_t text_estimate_tokens(const char *data, size_t len) {
    if (!data || len == 0) {
        return 0;
    }
    const unsigned char *s = (const unsigned char *)data;
    size_t half_tokens = 0;
    size_t i = 0;

    while (i < len) {
        unsigned char c = s[i];
        if (c < 0x80u) {
            if (isalnum(c) || c == '_') {
                size_t start = i;
                while (i < len && s[i] < 0x80u && (isalnum(s[i]) || s[i] == '_')) {
                    ++i;
                }
                size_t run = i - start;
                half_tokens += 2u * ((run + 3u) / 4u);
            } else if (c == ' ' || c == '\t') {
                size_t start = i;
                while (i < len && (s[i] == ' ' || s[i] == '\t')) {
                    ++i;
                }
                size_t run = i - start;
                if (run >= 4) {
                    half_tokens += ((run + 3u) / 4u);
                }
            } else if (c == '\n' || c == '\r') {
                if (c == '\r' && i + 1 < len && s[i + 1] == '\n') {
                    i += 2;
                } else {
                    ++i;
                }
                half_tokens += 1u;
            } else {
                size_t start = i;
                while (i < len && s[i] < 0x80u && !isalnum(s[i]) && s[i] != '_' &&
                       s[i] != ' ' && s[i] != '\t' && s[i] != '\n' && s[i] != '\r') {
                    ++i;
                }
                size_t run = i - start;
                half_tokens += run + 1u;
            }
        } else {
            uint32_t cp = 0;
            size_t step = 0;
            if (decode_utf8(s + i, len - i, &cp, &step)) {
                half_tokens += (cp >= 0x2E80u) ? 3u : 2u;
                i += step;
            } else {
                half_tokens += 2u;
                ++i;
            }
        }
    }

    size_t tokens = (half_tokens + 1u) / 2u;
    return tokens ? tokens : 1u;
}

static int eq_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

const char *text_detect_lang(const char *filename) {
    if (!filename) {
        return "";
    }
    const char *slash = strrchr(filename, '/');
    const char *base = slash ? slash + 1 : filename;

    if (eq_ci(base, "Makefile") || eq_ci(base, "GNUmakefile")) return "makefile";
    if (eq_ci(base, "CMakeLists.txt")) return "cmake";
    if (eq_ci(base, "Dockerfile")) return "dockerfile";
    if (eq_ci(base, ".gitignore")) return "gitignore";

    const char *dot = strrchr(base, '.');
    if (!dot || dot == base) {
        return "";
    }
    const char *ext = dot + 1;

    static const struct {
        const char *ext;
        const char *lang;
    } map[] = {
        {"c", "c"}, {"h", "c"},
        {"cc", "cpp"}, {"cpp", "cpp"}, {"cxx", "cpp"}, {"hpp", "cpp"}, {"hh", "cpp"},
        {"py", "python"}, {"pyi", "python"},
        {"js", "javascript"}, {"mjs", "javascript"}, {"cjs", "javascript"}, {"jsx", "jsx"},
        {"ts", "typescript"}, {"mts", "typescript"}, {"tsx", "tsx"},
        {"rs", "rust"}, {"go", "go"}, {"java", "java"}, {"kt", "kotlin"}, {"cs", "csharp"},
        {"rb", "ruby"}, {"php", "php"}, {"swift", "swift"}, {"lua", "lua"},
        {"sh", "bash"}, {"bash", "bash"}, {"zsh", "bash"}, {"ps1", "powershell"}, {"bat", "batch"},
        {"json", "json"}, {"jsonc", "json"}, {"yaml", "yaml"}, {"yml", "yaml"}, {"toml", "toml"},
        {"xml", "xml"}, {"html", "html"}, {"htm", "html"}, {"css", "css"}, {"scss", "scss"},
        {"md", "markdown"}, {"sql", "sql"}, {"ini", "ini"}, {"cfg", "ini"},
        {"cmake", "cmake"}, {"mk", "makefile"}, {"asm", "asm"}, {"s", "asm"},
        {"cu", "cuda"}, {"cuh", "cuda"}, {"txt", "text"}
    };
    size_t n = sizeof(map) / sizeof(map[0]);
    for (size_t i = 0; i < n; ++i) {
        if (eq_ci(ext, map[i].ext)) {
            return map[i].lang;
        }
    }
    return "";
}

const char *text_detect_ext_label(const char *filename) {
    const char *lang = text_detect_lang(filename);
    if (lang[0] != '\0') {
        return lang;
    }
    const char *slash = strrchr(filename, '/');
    const char *base = slash ? slash + 1 : filename;
    const char *dot = strrchr(base, '.');
    if (dot && dot != base && dot[1] != '\0') {
        return dot;
    }
    return "other";
}
