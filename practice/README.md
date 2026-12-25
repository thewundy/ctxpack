# `practice/` 专项挖空练习

这 3 道独立练习与 `ctxpack` 主工程完全解耦，专门针对你在做系统/工具类 C 项目时最容易踩坑的 3 个底层点设计：

| 编号 | 文件 | 考察核心 | 对应主工程参考 |
| :--- | :--- | :--- | :--- |
| 01 | `01_tree_render.c` | 递归遍历、前缀状态传递、输出缓冲区边界检查 | `src/fmt.c` (`render_tree_rec`) |
| 02 | `02_glob_match.c` | `*` / `?` / `**` 匹配、`const char *` 指针推进、防指数回溯 | `src/glob.c` (`glob_match`) |
| 03 | `03_utf8_check.c` | UTF-8 位掩码与移位解码、过长编码/代理区/截断边界 | `src/text.c` (`decode_utf8`) |

## 编译与运行（Windows MinGW）

在仓库根目录执行（或在 VS Code 终端中运行）：

```powershell
# 编译（初始 TODO 状态下也可无警告通过 -std=c11 -Wall -Wextra -Werror）
gcc -std=c11 -Wall -Wextra -Werror -Ipractice practice/01_tree_render.c practice/02_glob_match.c practice/03_utf8_check.c practice/test_practice.c -o practice_tests.exe

# 运行全部 3 题测试
.\practice_tests.exe

# 也可以按题号单独验证（1 / 2 / 3）
.\practice_tests.exe 1
.\practice_tests.exe 2
.\practice_tests.exe 3
```

或者直接用根目录 `Makefile` 检查编译：

```powershell
mingw32-make practice-build
```

## 建议刷题顺序

1. **先做 `03_utf8_check.c`**：逻辑自包含，先把位掩码（`&`）、移位（`<<`）、无符号字节和数组越界检查练稳。
2. **再做 `01_tree_render.c`**：结构最直观的树递归，重点观察“最后一项的竖线为什么会消失”。
3. **最后做 `02_glob_match.c`**：先过普通 `*` / `?`，再加 `**`，最后确认 `a*a*...*b` 最坏用例不会卡死。
4. 做完每题后，可以打开主工程对应源码对比实现差异和边界处理。
