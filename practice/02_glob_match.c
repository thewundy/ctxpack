#include "practice.h"

/*
 * 练习 02：通配符匹配（专项巩固：递归、const char * 指针推进、防指数回溯）
 *
 * 需要支持的语法：
 *   - '*'  ：匹配段内 0 个或多个非 '/' 字符
 *   - '?'  ：匹配单个非 '/' 字符
 *   - '**' ：作为独立路径段匹配 0 层或多层目录（如 "src/ ** /test.c" 匹配 "src/test.c" 和 "src/a/b/test.c"）
 *
 * 思路提示：
 *   1. 先实现一个段内匹配函数 match_seg(p, plen, t, tlen)，用迭代星号回退（star_p / star_t）
 *      避免 "a*a*a*...*b" 触发指数级递归超时。
 *   2. 再按 '/' 切分路径段进行匹配：遇到 "**" 时合并连续的 "**"，尝试匹配 0 段或消费 1 段继续匹配。
 *   3. 边界检查：pattern == NULL || text == NULL 时返回 0；空串匹配空串返回 1。
 */
int practice_glob_match(const char *pattern, const char *text) {
    /* TODO: 删除下方占位代码，完成通配符匹配实现 */
    (void)pattern;
    (void)text;
    return 0;
}
