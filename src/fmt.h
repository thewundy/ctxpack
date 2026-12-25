#ifndef CTXPACK_FMT_H
#define CTXPACK_FMT_H

#include "buf.h"
#include "cli.h"
#include "fs.h"

/* Recursively renders the directory tree into `out` (Unicode or ASCII connectors). */
int fmt_render_tree(const FsNode *root, int ascii_mode, CtxBuf *out);

/* Builds the formatted Markdown or XML payload, enforcing line-aligned --max-tokens budget. */
int fmt_build_output(const CtxConfig *cfg, WalkResult *res, CtxBuf *out);

#endif
