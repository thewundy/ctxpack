#include "practice.h"

/*
 * 练习 01：递归目录树渲染（专项巩固：递归、前缀状态传递、缓冲区边界）
 *
 * 目标输出示例：
 *   root/
 *   |-- src/
 *   |   |-- a.c
 *   |   \-- b.c
 *   \-- README.md
 *
 * 思路提示：
 *   1. 先写一个 static 辅助函数安全追加字符串到 out（检查 pos + n < cap）。
 *   2. 再写一个 static 递归函数 render_children(node, prefix, out, cap, &pos)：
 *      - 遍历 node->children[0 .. child_count - 1]
 *      - 判断 is_last = (i + 1 == node->child_count)
 *      - 输出 prefix + (is_last ? "\\-- " : "|-- ") + child->name + (is_dir ? "/" : "") + "\n"
 *      - 若 child->is_dir && child->child_count > 0，拼接下一层前缀并递归调用
 *   3. 注意：如果上一层已经是最后一个节点，下一层垂直引导线应为空格 "    "，而不是 "|   "。
 */
int practice_render_tree(const PNode *root, char *out, size_t cap) {
    /* TODO: 删除下方占位代码，完成递归目录树渲染实现 */
    (void)root;
    (void)out;
    (void)cap;
    return -1;
}
