#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#endif

#include "buf.h"
#include "cli.h"
#include "fmt.h"
#include "fs.h"
#include "glob.h"
#include "text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <direct.h>
#include <windows.h>
#define MKDIR(p) _mkdir(p)
#define RMDIR(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define MKDIR(p) mkdir((p), 0755)
#define RMDIR(p) rmdir(p)
#endif

static int g_pass = 0;
static int g_fail = 0;

#define EXPECT(cond) do { \
    if (cond) { \
        ++g_pass; \
    } else { \
        ++g_fail; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

static void test_buf(void) {
    CtxBuf b;
    buf_init(&b);
    EXPECT(buf_puts(&b, "hello"));
    EXPECT(buf_putc(&b, ' '));
    EXPECT(buf_printf(&b, "world %d", 42));
    EXPECT(b.len == 14);
    EXPECT(strcmp(b.data, "hello world 42") == 0);
    buf_clear(&b);
    EXPECT(b.len == 0 && b.data[0] == '\0');
    buf_free(&b);
    EXPECT(b.data == NULL && b.cap == 0);
}

static void test_glob(void) {
    EXPECT(glob_match("*.c", "main.c"));
    EXPECT(!glob_match("*.c", "src/main.c"));
    EXPECT(glob_match("**/*.c", "main.c"));
    EXPECT(glob_match("**/*.c", "src/main.c"));
    EXPECT(glob_match("**/*.c", "a/b/c/main.c"));
    EXPECT(glob_match("src/**/test_*.c", "src/test_a.c"));
    EXPECT(glob_match("src/**/test_*.c", "src/x/y/test_b.c"));
    EXPECT(!glob_match("src/**/test_*.c", "lib/x/test_b.c"));
    EXPECT(glob_match("file?.txt", "file1.txt"));
    EXPECT(!glob_match("file?.txt", "file12.txt"));
    EXPECT(glob_match("a/[0-9][a-z].h", "a/7z.h"));
    EXPECT(!glob_match("a/[!0-9].h", "a/5.h"));
    EXPECT(glob_match("a/[!0-9].h", "a/x.h"));
    EXPECT(glob_match("docs/**", "docs/a/b/c.md"));

    /* Worst-case backtracking patterns must finish in linear/polynomial time. */
    double t0 = fs_now_ms();
    EXPECT(!glob_match(
        "a*a*a*a*a*a*a*a*a*a*a*a*a*a*b",
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaac"));
    EXPECT(!glob_match(
        "**/a/**/a/**/a/**/a/**/a/**/a/**/z",
        "a/a/a/a/a/a/a/a/a/a/a/a/a/a/a/a/a/a/a/x"));
    EXPECT(glob_match("a**/b", "a/x/b") == 0);
    EXPECT(glob_match("a/**/**/**/b***c", "a/x/y/z/b123456c") == 1);
    double dt = fs_now_ms() - t0;
    EXPECT(dt < 200.0);
}

static void test_gitignore(void) {
    IgnoreSet set;
    ignore_init(&set);
    const char *gi =
        "# comment\n"
        "*.log\n"
        "!keep.log\n"
        "build/\n"
        "/root_only.txt\n";
    EXPECT(ignore_load_buffer(&set, "", gi, strlen(gi)));
    EXPECT(ignore_is_ignored(&set, "debug.log", 0));
    EXPECT(ignore_is_ignored(&set, "sub/debug.log", 0));
    EXPECT(!ignore_is_ignored(&set, "keep.log", 0));
    EXPECT(ignore_is_ignored(&set, "build", 1));
    EXPECT(!ignore_is_ignored(&set, "build", 0));
    EXPECT(ignore_is_ignored(&set, "root_only.txt", 0));
    EXPECT(!ignore_is_ignored(&set, "sub/root_only.txt", 0));

    size_t saved = set.count;
    const char *sub_gi = "*.tmp\nlocal.txt\n";
    EXPECT(ignore_load_buffer(&set, "src", sub_gi, strlen(sub_gi)));
    EXPECT(ignore_is_ignored(&set, "src/a.tmp", 0));
    EXPECT(ignore_is_ignored(&set, "src/deep/local.txt", 0));
    EXPECT(!ignore_is_ignored(&set, "other/a.tmp", 0));
    EXPECT(!ignore_is_ignored(&set, "local.txt", 0));
    ignore_truncate(&set, saved);
    EXPECT(!ignore_is_ignored(&set, "src/a.tmp", 0));

    ignore_free(&set);
}

static void test_text_binary_and_encoding(void) {
    /* Empty buffer must not divide by zero or report binary. */
    EXPECT(!text_is_binary((const unsigned char *)"", 0));
    EXPECT(text_detect_encoding((const unsigned char *)"", 0) == ENC_UTF8);

    const unsigned char ascii[] = "int main(void) { return 0; }\n";
    EXPECT(!text_is_binary(ascii, sizeof(ascii) - 1));
    EXPECT(text_detect_encoding(ascii, sizeof(ascii) - 1) == ENC_UTF8);

    /* UTF-8 Chinese text */
    const unsigned char utf8_zh[] = "\xE4\xBD\xA0\xE5\xA5\xBD\xEF\xBC\x8C\xE4\xB8\x96\xE7\x95\x8C\n";
    EXPECT(!text_is_binary(utf8_zh, sizeof(utf8_zh) - 1));
    EXPECT(text_detect_encoding(utf8_zh, sizeof(utf8_zh) - 1) == ENC_UTF8);

    /* UTF-8 with BOM */
    const unsigned char bom[] = { 0xEF, 0xBB, 0xBF, 'a', 'b', '\n' };
    EXPECT(!text_is_binary(bom, sizeof(bom)));
    EXPECT(text_detect_encoding(bom, sizeof(bom)) == ENC_UTF8_BOM);
    EXPECT(text_skip_utf8_bom(bom, sizeof(bom)) == 3);

    /* Legacy GBK Chinese ("// 你好世界\n"): NOT binary, encoding is ENC_NON_UTF8. */
    const unsigned char gbk_zh[] = {
        '/', '/', ' ', 0xC4, 0xE3, 0xBA, 0xC3, 0xCA, 0xC0, 0xBD, 0xE7, '\n'
    };
    EXPECT(!text_is_binary(gbk_zh, sizeof(gbk_zh)));
    EXPECT(text_detect_encoding(gbk_zh, sizeof(gbk_zh)) == ENC_NON_UTF8);

    /* Binary with NUL byte (also covers UTF-16LE/BE). */
    const unsigned char bin_nul[] = { 'P', 'K', 0x03, 0x04, 0x00, 0x14 };
    EXPECT(text_is_binary(bin_nul, sizeof(bin_nul)));

    /* Binary with >5% control characters (without NUL). */
    unsigned char ctrl_heavy[40];
    memset(ctrl_heavy, 'A', sizeof(ctrl_heavy));
    ctrl_heavy[0] = 0x01;
    ctrl_heavy[1] = 0x02;
    ctrl_heavy[2] = 0x03;
    EXPECT(text_is_binary(ctrl_heavy, sizeof(ctrl_heavy)));

    /* UTF-8 buffer > 8 KiB with a 3-byte Chinese rune straddling byte 8192. */
    size_t big_len = 8191 + 3 + 10;
    unsigned char *big_utf8 = (unsigned char *)malloc(big_len);
    EXPECT(big_utf8 != NULL);
    if (big_utf8) {
        memset(big_utf8, 'a', 8191);
        big_utf8[8191] = 0xE4;
        big_utf8[8192] = 0xBD;
        big_utf8[8193] = 0xA0;
        memset(big_utf8 + 8194, 'b', 10);
        EXPECT(!text_is_binary(big_utf8, big_len));
        EXPECT(text_detect_encoding(big_utf8, big_len) == ENC_UTF8);

        /* Corrupt a byte past 8 KiB: full-buffer scan must detect ENC_NON_UTF8. */
        big_utf8[8195] = 0xFF;
        EXPECT(text_detect_encoding(big_utf8, big_len) == ENC_NON_UTF8);
        free(big_utf8);
    }

    EXPECT(text_count_lines("", 0) == 0);
    EXPECT(text_count_lines("a", 1) == 1);
    EXPECT(text_count_lines("a\nb\n", 4) == 2);
    EXPECT(text_count_lines("a\nb", 3) == 2);

    size_t t_code = text_estimate_tokens((const char *)ascii, sizeof(ascii) - 1);
    EXPECT(t_code >= 6 && t_code <= 20);
    size_t t_zh = text_estimate_tokens((const char *)utf8_zh, sizeof(utf8_zh) - 1);
    EXPECT(t_zh >= 5 && t_zh <= 15);

    EXPECT(strcmp(text_detect_lang("src/main.c"), "c") == 0);
    EXPECT(strcmp(text_detect_lang("Makefile"), "makefile") == 0);
    EXPECT(strcmp(text_detect_lang("app.tsx"), "tsx") == 0);
}

static void test_cli(void) {
    size_t sz = 0;
    EXPECT(cli_parse_size("512K", &sz) && sz == 512u * 1024u);
    EXPECT(cli_parse_size("2m", &sz) && sz == 2u * 1024u * 1024u);
    EXPECT(cli_parse_size("100", &sz) && sz == 100u);
    EXPECT(!cli_parse_size("-5", &sz));
    EXPECT(!cli_parse_size("12x", &sz));

    char *argv[] = {
        "ctxpack", "./demo", "-f", "xml", "-n", "-i", "*.tmp",
        "-I", "*.c", "--max-tokens", "16k", "--ascii", "-q"
    };
    CtxConfig cfg;
    config_init(&cfg);
    char err[128] = {0};
    EXPECT(cli_parse((int)(sizeof(argv) / sizeof(argv[0])), argv, &cfg, err, sizeof(err)));
    EXPECT(strcmp(cfg.root_path, "./demo") == 0);
    EXPECT(cfg.format == FMT_XML);
    EXPECT((cfg.flags & OPT_LINE_NUMBERS) != 0);
    EXPECT((cfg.flags & OPT_ASCII_TREE) != 0);
    EXPECT((cfg.flags & OPT_QUIET) != 0);
    EXPECT(cfg.max_tokens == 16000u);
    EXPECT(cfg.extra_ignores.count == 1 && strcmp(cfg.extra_ignores.items[0], "*.tmp") == 0);
    EXPECT(cfg.includes.count == 1 && strcmp(cfg.includes.items[0], "*.c") == 0);
    config_free(&cfg);

    char *bad_argv[] = { "ctxpack", "-f", "yaml" };
    config_init(&cfg);
    EXPECT(!cli_parse(3, bad_argv, &cfg, err, sizeof(err)));
    config_free(&cfg);
}

static void test_fixture_integration(void) {
    const char *root = "ctxpack_test_fixture";
    const char *sub = "ctxpack_test_fixture/sub";
    const char *nested = "ctxpack_test_fixture/sub/nested";
    const char *ign_dir = "ctxpack_test_fixture/ignored_dir";
    const char *git_dir = "ctxpack_test_fixture/.git";

    MKDIR(root);
    MKDIR(sub);
    MKDIR(nested);
    MKDIR(ign_dir);
    MKDIR(git_dir);

    const char *root_gi = "*.log\n!keep.log\nignored_dir/\n";
    const char *sub_gi = "local_skip.txt\n";
    const char *utf8_src =
        "// \xE4\xB8\xAD\xE6\x96\x87\xE6\xB3\xA8\xE9\x87\x8A\n"
        "int add(int a, int b) {\n"
        "    return a + b;\n"
        "}\n";
    /* Valid GBK bytes: "// 你好\nint g = 1;\n" */
    const unsigned char gbk_src[] = {
        '/', '/', ' ', 0xC4, 0xE3, 0xBA, 0xC3, '\n',
        'i', 'n', 't', ' ', 'g', ' ', '=', ' ', '1', ';', '\n'
    };
    /* Invalid in UTF-8, CP936 (GBK), and CP1252 -> guaranteed [non-UTF-8] raw fallback. */
    const unsigned char non_utf8_raw[] = { 'x', '=', 0x81, ' ', 0x8F, '\n' };
    const char *md_src = "# Doc\n```c\nint x = 1;\n```\n";
    const unsigned char bin_data[] = { 0x7F, 'E', 'L', 'F', 0x00, 0x02, 0x01 };
    const char *oversized = "0123456789abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz\n";

    EXPECT(fs_write_file_all("ctxpack_test_fixture/.gitignore", root_gi, strlen(root_gi)));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/.git/HEAD", "ref: refs/heads/main\n", 21));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/sub/.gitignore", sub_gi, strlen(sub_gi)));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/sub/math.c", utf8_src, strlen(utf8_src)));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/sub/local_skip.txt", "skip me\n", 8));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/sub/nested/legacy_gbk.c", (const char *)gbk_src, sizeof(gbk_src)));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/raw_nonutf8.txt", (const char *)non_utf8_raw, sizeof(non_utf8_raw)));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/local_skip.txt", "root copy kept\n", 15));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/doc.md", md_src, strlen(md_src)));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/drop.log", "ignored\n", 8));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/keep.log", "negated keep\n", 13));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/ignored_dir/secret.c", "int hidden = 1;\n", 16));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/binary.dat", (const char *)bin_data, sizeof(bin_data)));
    EXPECT(fs_write_file_all("ctxpack_test_fixture/big.txt", oversized, strlen(oversized)));

#ifndef _WIN32
    /* Verify symlink cycle does not cause infinite recursion on POSIX. */
    int sym_ok = (symlink("..", "ctxpack_test_fixture/sub/loop_link") == 0);
    EXPECT(sym_ok);
#endif

    /* Test 1: Full walk with max_file_size=60 and -o pointing to a NOT-YET-EXISTING file inside root. */
    CtxConfig cfg;
    config_init(&cfg);
    cfg.root_path = root;
    cfg.output_path = "ctxpack_test_fixture/packed_out.md";
    cfg.max_file_size = 60;
    cfg.flags |= OPT_LINE_NUMBERS | OPT_ASCII_TREE;

    WalkResult res;
    char err[128] = {0};
    EXPECT(fs_walk(&cfg, &res, err, sizeof(err)));
    EXPECT(res.stats.files_binary == 1);
    EXPECT(res.stats.files_oversized == 1);
    /* Both legacy_gbk.c and raw_nonutf8.txt must be kept (transcoded or raw). */
    EXPECT(res.stats.files_non_utf8 + res.stats.files_transcoded >= 2);

    CtxBuf out;
    buf_init(&out);
    EXPECT(fmt_build_output(&cfg, &res, &out));
    /* Adaptive backtick fence for doc.md containing ```c */
    EXPECT(strstr(out.data, "````markdown") != NULL);
    /* UTF-8 Chinese source preserved with line numbers */
    EXPECT(strstr(out.data, "   1 | // \xE4\xB8\xAD\xE6\x96\x87\xE6\xB3\xA8\xE9\x87\x8A") != NULL);
    /* Legacy GBK and non-UTF-8 files must NOT be dropped. */
    EXPECT(strstr(out.data, "sub/nested/legacy_gbk.c") != NULL);
    EXPECT(strstr(out.data, "raw_nonutf8.txt") != NULL);
#ifdef _WIN32
    if (GetACP() == 936) {
        EXPECT(res.stats.files_transcoded >= 1);
        EXPECT(res.stats.files_non_utf8 >= 1);
        EXPECT(strstr(out.data, "\xE4\xBD\xA0\xE5\xA5\xBD") != NULL);
        EXPECT(strstr(out.data, "### `raw_nonutf8.txt` [non-UTF-8]") != NULL);
    }
#else
    EXPECT(res.stats.files_non_utf8 >= 2);
    EXPECT(strstr(out.data, "### `raw_nonutf8.txt` [non-UTF-8]") != NULL);
#endif
    /* Root local_skip.txt kept, sub/local_skip.txt ignored by nested .gitignore */
    EXPECT(strstr(out.data, "root copy kept") != NULL);
    EXPECT(strstr(out.data, "skip me") == NULL);
    /* Negation !keep.log works; drop.log, ignored_dir/secret.c, .git/HEAD, binary & oversized excluded */
    EXPECT(strstr(out.data, "negated keep") != NULL);
    EXPECT(strstr(out.data, "drop.log") == NULL);
    EXPECT(strstr(out.data, "secret.c") == NULL);
    EXPECT(strstr(out.data, "int hidden = 1;") == NULL);
    EXPECT(strstr(out.data, ".git/HEAD") == NULL);
    EXPECT(strstr(out.data, "refs/heads/main") == NULL);
    EXPECT(strstr(out.data, "binary.dat") == NULL);
    EXPECT(strstr(out.data, "big.txt") == NULL);

    /* Write packed_out.md, then re-walk to verify EXISTING -o file is also excluded. */
    EXPECT(fs_write_file_all(cfg.output_path, out.data, out.len));
    buf_free(&out);
    fs_walk_free(&res);

    WalkResult res2;
    EXPECT(fs_walk(&cfg, &res2, err, sizeof(err)));
    buf_init(&out);
    EXPECT(fmt_build_output(&cfg, &res2, &out));
    EXPECT(strstr(out.data, "packed_out.md") == NULL);
    buf_free(&out);

    /* Test 2: XML format + UTF-8 safe line-based --max-tokens budget truncation. */
    cfg.format = FMT_XML;
    EXPECT(fs_write_file_all("ctxpack_test_fixture/zh_lines.txt",
        "\xE7\xAC\xAC\xE4\xB8\x80\xE8\xA1\x8C\xE4\xB8\xAD\xE6\x96\x87\xE6\xB5\x8B\xE8\xAF\x95\n"
        "\xE7\xAC\xAC\xE4\xBA\x8C\xE8\xA1\x8C\xE4\xB8\xAD\xE6\x96\x87\xE6\xB5\x8B\xE8\xAF\x95\n"
        "\xE7\xAC\xAC\xE4\xB8\x89\xE8\xA1\x8C\xE4\xB8\xAD\xE6\x96\x87\xE6\xB5\x8B\xE8\xAF\x95\n",
        66));
    fs_walk_free(&res2);

    CtxConfig bcfg;
    config_init(&bcfg);
    bcfg.root_path = "ctxpack_test_fixture/zh_lines.txt";
    bcfg.format = FMT_XML;
    bcfg.max_tokens = 70;
    WalkResult bres;
    EXPECT(fs_walk(&bcfg, &bres, err, sizeof(err)));
    buf_init(&out);
    EXPECT(fmt_build_output(&bcfg, &bres, &out));
    EXPECT(strstr(out.data, "<repository>") != NULL);
    EXPECT(strstr(out.data, "</repository>") != NULL);
    /* Line-based budget cut must never split a UTF-8 sequence. */
    EXPECT(text_detect_encoding((const unsigned char *)out.data, out.len) == ENC_UTF8);
    buf_free(&out);
    fs_walk_free(&bres);
    config_free(&bcfg);

    /* Direct formatter test for [non-UTF-8] tag independent of host ANSI code page. */
    FsNode raw_node;
    memset(&raw_node, 0, sizeof(raw_node));
    raw_node.name = "raw.bin.txt";
    raw_node.rel_path = "raw.bin.txt";
    raw_node.content = "abc\n";
    raw_node.size = 4;
    raw_node.lines = 1;
    raw_node.tokens = 1;
    raw_node.encoding = ENC_NON_UTF8;
    FsNode *raw_arr[1] = { &raw_node };
    WalkResult mock_res;
    memset(&mock_res, 0, sizeof(mock_res));
    mock_res.root = &raw_node;
    mock_res.files = raw_arr;
    mock_res.file_count = 1;

    CtxConfig mcfg;
    config_init(&mcfg);
    buf_init(&out);
    EXPECT(fmt_build_output(&mcfg, &mock_res, &out));
    EXPECT(strstr(out.data, "### `raw.bin.txt` [non-UTF-8]") != NULL);
    buf_free(&out);
    mcfg.format = FMT_XML;
    buf_init(&out);
    EXPECT(fmt_build_output(&mcfg, &mock_res, &out));
    EXPECT(strstr(out.data, "encoding=\"non-utf8\"") != NULL);
    buf_free(&out);
    config_free(&mcfg);

    config_free(&cfg);

    /* Cleanup temporary fixture completely. */
#ifndef _WIN32
    unlink("ctxpack_test_fixture/sub/loop_link");
#endif
    remove("ctxpack_test_fixture/zh_lines.txt");
    remove("ctxpack_test_fixture/packed_out.md");
    remove("ctxpack_test_fixture/big.txt");
    remove("ctxpack_test_fixture/binary.dat");
    remove("ctxpack_test_fixture/ignored_dir/secret.c");
    remove("ctxpack_test_fixture/keep.log");
    remove("ctxpack_test_fixture/drop.log");
    remove("ctxpack_test_fixture/doc.md");
    remove("ctxpack_test_fixture/local_skip.txt");
    remove("ctxpack_test_fixture/raw_nonutf8.txt");
    remove("ctxpack_test_fixture/sub/nested/legacy_gbk.c");
    remove("ctxpack_test_fixture/sub/local_skip.txt");
    remove("ctxpack_test_fixture/sub/math.c");
    remove("ctxpack_test_fixture/sub/.gitignore");
    remove("ctxpack_test_fixture/.git/HEAD");
    remove("ctxpack_test_fixture/.gitignore");
    RMDIR(git_dir);
    RMDIR(ign_dir);
    RMDIR(nested);
    RMDIR(sub);
    RMDIR(root);
}

int main(void) {
    test_buf();
    test_glob();
    test_gitignore();
    test_text_binary_and_encoding();
    test_cli();
    test_fixture_integration();

    printf("ctxpack tests: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
