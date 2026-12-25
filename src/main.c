#include "buf.h"
#include "cli.h"
#include "clip.h"
#include "fmt.h"
#include "fs.h"
#include "stats.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    ConsoleState console_st;
    fs_init_console(&console_st);

    int uargc = argc;
    char **uargv = argv;
    int own_args = fs_get_utf8_args(&uargc, &uargv);

    CtxConfig cfg;
    config_init(&cfg);

    int exit_code = 0;
    char err[256] = {0};
    if (!cli_parse(uargc, uargv, &cfg, err, sizeof(err))) {
        fprintf(stderr, "ctxpack: %s\n", err);
        exit_code = 2;
        goto cleanup;
    }

    if (cfg.flags & OPT_SHOW_HELP) {
        cli_print_help();
        goto cleanup;
    }
    if (cfg.flags & OPT_SHOW_VERSION) {
        cli_print_version();
        goto cleanup;
    }

    double t0 = fs_now_ms();
    WalkResult res;
    if (!fs_walk(&cfg, &res, err, sizeof(err))) {
        fprintf(stderr, "ctxpack: %s\n", err);
        exit_code = 1;
        goto cleanup;
    }

    int copied = 0;
    size_t out_bytes = 0;

    if (!(cfg.flags & OPT_STATS_ONLY)) {
        CtxBuf out;
        buf_init(&out);
        if (!fmt_build_output(&cfg, &res, &out)) {
            fprintf(stderr, "ctxpack: failed to format output (out of memory)\n");
            buf_free(&out);
            fs_walk_free(&res);
            exit_code = 1;
            goto cleanup;
        }
        out_bytes = out.len;

        if (cfg.output_path) {
            if (!fs_write_file_all(cfg.output_path, out.data ? out.data : "", out.len)) {
                fprintf(stderr, "ctxpack: failed to write '%s'\n", cfg.output_path);
                exit_code = 1;
            }
        }
        if ((cfg.flags & OPT_COPY_CLIPBOARD) && exit_code == 0) {
            if (clip_copy_utf8(out.data ? out.data : "", out.len, err, sizeof(err))) {
                copied = 1;
            } else {
                fprintf(stderr, "ctxpack: clipboard warning: %s\n", err);
            }
        }
        if (!cfg.output_path && !(cfg.flags & OPT_COPY_CLIPBOARD) && exit_code == 0) {
            if (out.len > 0) {
                fwrite(out.data, 1, out.len, stdout);
            }
        }
        buf_free(&out);
    }

    double elapsed = fs_now_ms() - t0;
    int use_color = console_st.stderr_is_tty &&
                    !(cfg.flags & OPT_NO_COLOR) &&
                    (getenv("NO_COLOR") == NULL);
    if (exit_code == 0 && (!(cfg.flags & OPT_QUIET) || (cfg.flags & OPT_STATS_ONLY))) {
        stats_print_report(&cfg, &res, elapsed, out_bytes, copied, use_color);
    }

    fs_walk_free(&res);

cleanup:
    config_free(&cfg);
    if (own_args) {
        fs_free_utf8_args(uargc, uargv);
    }
    fs_restore_console(&console_st);
    return exit_code;
}
