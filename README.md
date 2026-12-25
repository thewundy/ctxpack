# ctxpack

[中文文档](README.zh-CN.md)

A fast, zero-dependency **C11** CLI that packs a local repository into clean, LLM-ready Markdown or XML context — complete with a directory tree, heuristic token estimates, `.gitignore` filtering, and native clipboard copy.

No Node.js, no Python runtime, no `node_modules`: builds to a single **~82 KB** standalone executable that scans typical repositories in a few milliseconds.

## Features

- **Zero dependencies & tiny footprint**: Pure ISO C11 with minimal OS wrappers (`Win32` / `POSIX`).
- **Markdown & XML output**: Adaptive Markdown backtick fences (automatically uses ```` ```` ```` when source files contain ```` ``` ````) and properly escaped XML (`-f xml`).
- **Heuristic token analysis & budget cap**: Terminal report with per-file bar chart, per-language summary, and line-aligned `--max-tokens` truncation (never splits a multi-byte UTF-8 character).
  > **Note**: All token numbers are **heuristic estimates** (calibrated for ASCII code & CJK text), not exact model-specific BPE counts.
- **Separated binary & encoding detection**:
  - Binary files are detected via NUL (`0x00`) bytes and control-character ratio (`>5%` in the first 8 KiB) — **never** by rejecting non-UTF-8 high bytes.
  - Note: UTF-16 files contain `0x00` bytes and are skipped as binary.
  - Full-buffer UTF-8 validation avoids misclassifying multi-byte characters split across buffer boundaries.
  - Legacy non-UTF-8 source files (e.g., GBK/ANSI) are **preserved, not dropped**: on Windows, `ctxpack` transcodes them to UTF-8 via `MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, ...)` (depends on the system ANSI code page, typically **CP936** on Simplified Chinese Windows); if conversion fails or on non-Windows platforms, bytes are passed through untouched and tagged `[non-UTF-8]`.
- **Native Windows UTF-8 clipboard (`--copy`)**: Writes `CF_UNICODETEXT` directly via Win32 API (no `clip.exe` encoding mangling with CJK text); falls back to `pbcopy` / `wl-copy` / `xclip` / `xsel` on macOS/Linux.
- **Safe traversal**: Skips `.git/` by default, skips symlinks and Windows junctions to prevent cycles, caps recursion depth (`FS_MAX_RECURSION_DEPTH = 64`), skips oversized files (default `512K`), and automatically excludes its own `-o` output path (even before the output file exists).

## Quick Start

### Build from Source

**Windows (MinGW-w64 GCC):**
```powershell
mingw32-make release
```

**Linux / macOS (GCC or Clang):**
```bash
make release
```

### Usage

```bash
# Pack current directory into Markdown
ctxpack . -o context.md

# Pack src/ as XML with line numbers and copy straight to clipboard
ctxpack ./src -f xml -n --copy

# Only pack C headers/sources within an estimated 32k-token budget
ctxpack . -I "*.c" -I "*.h" --max-tokens 32k -o c_ctx.md

# Inspect estimated token distribution without writing output
ctxpack . --stats-only --top 10

# Print directory tree only
ctxpack . --tree-only --ascii -q
```

### Sample Terminal Output

```text
ctxpack 0.1.0 (3.65 ms)
  Files   : 19 packed (skipped: 2 ignored, 0 binary, 0 oversized)
  Volume  : 3346 lines, 100.4 KB raw
  Tokens  : ~37094 (estimated, heuristic)

Top 8 files by estimated tokens:
  ████████████████   8719 (23.5%)  src/fs.c
  ███████████░░░░░   6076 (16.4%)  tests/test_main.c
  ███████░░░░░░░░░   3930 (10.6%)  src/glob.c
  ███████░░░░░░░░░   3544 ( 9.6%)  src/cli.c
  ██████░░░░░░░░░░   3235 ( 8.7%)  src/fmt.c
  █████░░░░░░░░░░░   2883 ( 7.8%)  src/text.c
  █████░░░░░░░░░░░   2583 ( 7.0%)  src/stats.c
  ██░░░░░░░░░░░░░░   1021 ( 2.8%)  src/clip.c

By language (estimated tokens):
  c             18 files   36461 est. tokens (98.3%)
  makefile       1 files     633 est. tokens ( 1.7%)
```

## CLI Options

| Flag | Description |
| :--- | :--- |
| `-o, --output <file>` | Write packed context to `<file>` (default: `stdout`) |
| `-f, --format <md\|xml>` | Output format: `md` or `xml` (default: `md`) |
| `-c, --copy` | Copy packed output to system clipboard |
| `-n, --line-numbers` | Prefix each code line with line numbers |
| `-i, --ignore <glob>` | Exclude matching paths (repeatable, overrides `.gitignore`) |
| `-I, --include <glob>` | Include only matching files (repeatable) |
| `--max-tokens <N>` | Estimated token budget cap, e.g. `32k` (`0` = unlimited) |
| `--max-file-size <sz>` | Skip files larger than `<sz>`, e.g. `512K`, `2M` (default: `512K`) |
| `--max-depth <N>` | Max directory depth (`0` = default safety cap `64`) |
| `--top <N>` | Top N files displayed in terminal stats (default: `8`) |
| `--hidden` | Include hidden dotfiles/directories |
| `--no-gitignore` | Do not load `.gitignore` files |
| `--no-default-ignore` | Disable built-in ignore list (`.git/`, build dirs, binaries, `.env`) |
| `--tree-only` | Output directory tree only |
| `--stats-only` | Print terminal statistics only |
| `--ascii` | Use ASCII tree connectors (`\|--`, `\--`) instead of Unicode |
| `--no-color` | Disable ANSI colors in stderr summary (also respects `NO_COLOR`) |
| `-q, --quiet` | Suppress stderr summary report |

## `.gitignore` Support (v0.1 Subset)

**Supported:**
- Blank lines and `#` comments
- Single-segment wildcards `*`, `?`, character classes `[abc]` / `[a-z]` / `[!0-9]`
- Recursive globstar `**` (with non-exponential iterative backtracking)
- Directory-only patterns (`build/`) — ignored directories are pruned before descending
- Anchored paths (`/root_only.txt`, `sub/file.txt`)
- Negation patterns (`!keep.log`) with last-match-wins semantics
- Nested `.gitignore` files scoped relative to their containing directory

**Not yet supported in v0.1:**
- Global `~/.gitignore` and `.git/info/exclude`
- Complex mid-pattern backslash escapes and trailing escaped spaces
- Re-including files inside an already-ignored parent directory

## Architecture & Testing

```text
src/
├── main.c       # CLI orchestration & console codepage save/restore
├── cli.h/.c     # Bitmask flags, argument & size parsing
├── buf.h/.c     # Overflow-checked dynamic byte buffer
├── glob.h/.c    # Non-exponential glob matcher & nested .gitignore rule stack
├── text.h/.c    # Binary check, full-buffer UTF-8 bit validator, token estimator
├── fs.h/.c      # Cross-platform UTF-8 FS, recursive walker, Win32 CP_ACP transcoding
├── fmt.h/.c     # Recursive tree renderer, Markdown/XML builders, line-aligned budget cut
├── stats.h/.c   # Token/language aggregation & terminal bar chart
└── clip.h/.c    # Win32 CF_UNICODETEXT & POSIX clipboard helpers
tests/
└── test_main.c  # Self-contained fixture tests (UTF-8 CJK, GBK, binary, nested .gitignore, worst-case glob)
practice/        # Standalone C fill-in-the-blank exercises (tree recursion, glob, UTF-8 bit ops)
```

Run tests locally:
```powershell
mingw32-make test   # Windows
make test           # Linux / macOS
```

Linux CI additionally runs the entire test suite under GCC and Clang with `-fsanitize=address,undefined`.

## License

[MIT](LICENSE)
