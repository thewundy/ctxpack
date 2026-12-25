#include "practice.h"

#include <stdio.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond) do { \
    if (cond) { \
        ++g_pass; \
    } else { \
        ++g_fail; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

static void run_ex01(void) {
    printf("[Exercise 01] tree render\n");
    const PNode f_a = { "a.c", 0, NULL, 0 };
    const PNode f_b = { "b.c", 0, NULL, 0 };
    const PNode *src_ch[] = { &f_a, &f_b };
    const PNode d_src = { "src", 1, src_ch, 2 };
    const PNode f_doc = { "README.md", 0, NULL, 0 };
    const PNode *root_ch[] = { &d_src, &f_doc };
    const PNode root = { "demo", 1, root_ch, 2 };

    char buf[512];
    int n = practice_render_tree(&root, buf, sizeof(buf));
    const char *expected =
        "demo/\n"
        "|-- src/\n"
        "|   |-- a.c\n"
        "|   \\-- b.c\n"
        "\\-- README.md\n";
    CHECK(n == (int)strlen(expected));
    CHECK(n >= 0 && strcmp(buf, expected) == 0);

    /* Last child is a directory: grandchildren must use "    " instead of "|   ". */
    const PNode leaf = { "x.h", 0, NULL, 0 };
    const PNode *inc_ch[] = { &leaf };
    const PNode d_inc = { "inc", 1, inc_ch, 1 };
    const PNode *r2_ch[] = { &d_inc };
    const PNode r2 = { "proj", 1, r2_ch, 1 };
    const char *exp2 =
        "proj/\n"
        "\\-- inc/\n"
        "    \\-- x.h\n";
    n = practice_render_tree(&r2, buf, sizeof(buf));
    CHECK(n == (int)strlen(exp2));
    CHECK(n >= 0 && strcmp(buf, exp2) == 0);

    /* Buffer too small must return -1 safely without overflow. */
    char tiny[8];
    CHECK(practice_render_tree(&root, tiny, sizeof(tiny)) == -1);
    CHECK(practice_render_tree(NULL, buf, sizeof(buf)) == -1);
}

static void run_ex02(void) {
    printf("[Exercise 02] glob match\n");
    CHECK(practice_glob_match("*.c", "main.c") == 1);
    CHECK(practice_glob_match("*.c", "src/main.c") == 0);
    CHECK(practice_glob_match("file?.h", "file1.h") == 1);
    CHECK(practice_glob_match("file?.h", "file12.h") == 0);
    CHECK(practice_glob_match("**/*.c", "main.c") == 1);
    CHECK(practice_glob_match("**/*.c", "a/b/c/main.c") == 1);
    CHECK(practice_glob_match("src/**/test_*.c", "src/test_1.c") == 1);
    CHECK(practice_glob_match("src/**/test_*.c", "src/x/y/test_2.c") == 1);
    CHECK(practice_glob_match("src/**/test_*.c", "lib/x/test_2.c") == 0);
    CHECK(practice_glob_match("a*a*a*a*a*a*a*a*b", "aaaaaaaaaaaaaaaaaaaaaaaaaaac") == 0);
    CHECK(practice_glob_match(NULL, "a") == 0);
}

static void run_ex03(void) {
    printf("[Exercise 03] utf8 bit validation\n");
    size_t cp = 999;

    /* Empty input */
    CHECK(practice_utf8_validate((const unsigned char *)"", 0, &cp) == 1 && cp == 0);

    /* Pure ASCII */
    const unsigned char ascii[] = "hello";
    CHECK(practice_utf8_validate(ascii, 5, &cp) == 1 && cp == 5);

    /* 3-byte Chinese: "你好" (2 codepoints, 6 bytes) */
    const unsigned char zh[] = { 0xE4, 0xBD, 0xA0, 0xE5, 0xA5, 0xBD };
    CHECK(practice_utf8_validate(zh, sizeof(zh), &cp) == 1 && cp == 2);

    /* 4-byte emoji U+1F600 + ASCII '!' (2 codepoints) */
    const unsigned char emoji[] = { 0xF0, 0x9F, 0x98, 0x80, '!' };
    CHECK(practice_utf8_validate(emoji, sizeof(emoji), &cp) == 1 && cp == 2);

    /* NULL out_codepoints must be accepted */
    CHECK(practice_utf8_validate(zh, sizeof(zh), NULL) == 1);

    /* Overlong 2-byte encoding of '/' (0xC0 0xAF) -> invalid */
    const unsigned char overlong[] = { 0xC0, 0xAF };
    CHECK(practice_utf8_validate(overlong, sizeof(overlong), &cp) == 0);

    /* UTF-16 surrogate U+D800 (0xED 0xA0 0x80) -> invalid */
    const unsigned char surrogate[] = { 0xED, 0xA0, 0x80 };
    CHECK(practice_utf8_validate(surrogate, sizeof(surrogate), &cp) == 0);

    /* > U+10FFFF (0xF4 0x90 0x80 0x80) -> invalid */
    const unsigned char too_big[] = { 0xF4, 0x90, 0x80, 0x80 };
    CHECK(practice_utf8_validate(too_big, sizeof(too_big), &cp) == 0);

    /* Truncated 3-byte sequence at end of buffer -> invalid */
    const unsigned char trunc[] = { 0xE4, 0xBD };
    CHECK(practice_utf8_validate(trunc, sizeof(trunc), &cp) == 0);

    /* GBK bytes ("你好") -> invalid UTF-8 */
    const unsigned char gbk[] = { 0xC4, 0xE3, 0xBA, 0xC3 };
    CHECK(practice_utf8_validate(gbk, sizeof(gbk), &cp) == 0);
}

int main(int argc, char **argv) {
    int only = 0;
    if (argc >= 2) {
        if (strcmp(argv[1], "1") == 0) only = 1;
        else if (strcmp(argv[1], "2") == 0) only = 2;
        else if (strcmp(argv[1], "3") == 0) only = 3;
    }

    if (only == 0 || only == 1) run_ex01();
    if (only == 0 || only == 2) run_ex02();
    if (only == 0 || only == 3) run_ex03();

    printf("practice summary: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
