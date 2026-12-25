# ctxpack

[English README](README.md)

一个极速、零依赖的纯 **C11** 命令行工具，用于把本地代码仓库一键整理为适合大模型（ChatGPT / Claude / Gemini / DeepSeek）阅读的 Markdown 或 XML 上下文，内置目录树生成、启发式 Token 估算统计、`.gitignore` 过滤和原生剪贴板写入。

无需 Node.js / Python 运行时和庞大依赖包：编译后仅单个 **~82 KB** 可执行文件，毫秒级扫完常规代码库。

## 核心特性

- **零依赖、纯 C11**：仅依赖标准库与轻量系统接口（`Win32` / `POSIX`），`-std=c11 -Wall -Wextra -Werror` 零警告通过。
- **Markdown 与 XML 双格式**：Markdown 支持自适应反引号围栏（文件内容若包含 ```` ``` ````，外层自动升级为 ```` ```` ```` 防止代码块错乱）；XML 输出自动做实体转义。
- **启发式 Token 统计与预算控制**：在 `stderr` 输出带进度条的 Top N 文件与语言分布报告；支持 `--max-tokens` 按完整行边界截断（绝不切碎多字节 UTF-8 字符）。
  > **说明**：终端与 XML 中的 Token 数均为**启发式估算值**（针对英文代码与中文 CJK 做了区分），并非特定模型的精确 BPE 分词结果。
- **二进制检测与编码检测分离**：
  - 二进制判断只检查前 8 KiB 的 `0x00`（NUL 字节）与异常控制字符比例（> 5%），**不会**因为高字节 `0x80..0xFF` 误杀旧版 GBK/ANSI 源码。
  - 注：UTF-16 文本因包含 `0x00` 字节会按二进制跳过。
  - UTF-8 检测扫描完整文件缓冲，避免多字节中文被固定采样边界截断误判。
  - 遇到旧版非 UTF-8 源码（如 GBK/ANSI）**保留不丢弃**：在 Windows 下通过 `MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, ...)` 转为 UTF-8（依赖系统 ANSI 代码页，简体中文 Windows 通常为 **CP936**）；若转换失败或在 Linux/macOS 平台，则原样透传并标注 `[non-UTF-8]`。
- **Windows 原生中文剪贴板（`--copy`）**：直接通过 Win32 `CF_UNICODETEXT`（UTF-8 转 UTF-16LE）写入剪贴板，彻底规避 `clip.exe` 中文乱码；macOS/Linux 自动调用 `pbcopy` / `wl-copy` / `xclip` / `xsel`。
- **安全遍历边界**：默认忽略 `.git/` 与常见构建目录；自动跳过符号链接与 Windows Junction 防止死循环；内置递归深度上限（64 层）；跳过超大文件（默认 `512K`）；自动排除自身 `-o` 输出文件路径（即便输出文件尚未创建）。

## 快速开始

### 本地编译

**Windows（MinGW-w64 GCC）：**
```powershell
mingw32-make release
```

**Linux / macOS（GCC 或 Clang）：**
```bash
make release
```

### 常用命令

```bash
# 打包当前目录为 Markdown
ctxpack . -o context.md

# 打包 src/ 为 XML，附带行号并直接复制到剪贴板
ctxpack ./src -f xml -n --copy

# 仅打包 .c / .h 文件，限制估算 Token 预算为 32k
ctxpack . -I "*.c" -I "*.h" --max-tokens 32k -o c_ctx.md

# 仅查看终端估算统计（不输出正文）
ctxpack . --stats-only --top 10

# 仅输出目录树
ctxpack . --tree-only --ascii -q
```

### 实测输出示例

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

## `.gitignore` 支持范围（v0.1 子集）

**已支持：**
- 空行与 `#` 注释行
- 段内通配符 `*`、`?`、字符集 `[abc]` / `[a-z]` / `[!0-9]`
- 跨目录递归通配 `**`（采用非指数回溯实现，防最坏用例卡死）
- 目录限定规则（如 `build/`），命中后直接剪枝不进入子目录
- 路径锚定（`/root_only.txt`、`sub/file.txt`）
- 取反规则（`!keep.log`），按最后一条命中规则生效
- 根目录及嵌套子目录 `.gitignore`（相对其所在目录生效，退出递归时自动弹栈）

**v0.1 暂不支持：**
- 全局 `~/.gitignore` 与 `.git/info/exclude`
- 规则中间的复杂反斜杠转义与尾部转义空格
- 对已被忽略父目录内部的子文件重新取反包含

## 目录结构与测试

- `src/`：核心源码（按 `cli` / `buf` / `glob` / `text` / `fs` / `fmt` / `stats` / `clip` 模块拆分）
- `tests/test_main.c`：自带临时 fixture 的单元与集成测试（覆盖中文 UTF-8、GBK、不可解码非 UTF-8、二进制、嵌套 `.gitignore`、自输出排除、最坏回溯 glob、按行预算截断，跑完自动清理）
- `practice/`：脱离主工程的 3 道 C 语言专项挖空练习（树递归、glob 匹配、UTF-8 位检测）与配套自测，见 [practice/README.md](practice/README.md)

本地运行测试：
```powershell
mingw32-make test           # Windows MinGW
mingw32-make practice-build # 检查 practice/ 挖空代码无警告编译
```

GitHub Actions CI 会在 Linux 下使用 GCC / Clang + `-fsanitize=address,undefined` 自动验证内存安全与未定义行为，并在 Windows 下自动构建并测试 `ctxpack.exe`。

## 许可证

[MIT](LICENSE)
