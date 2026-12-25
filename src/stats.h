#ifndef CTXPACK_STATS_H
#define CTXPACK_STATS_H

#include "cli.h"
#include "fs.h"

/* Prints summary metrics, top files bar chart, and language breakdown to stderr. */
void stats_print_report(const CtxConfig *cfg, const WalkResult *res,
                        double elapsed_ms, size_t output_bytes,
                        int copied_clip, int use_color);

#endif
