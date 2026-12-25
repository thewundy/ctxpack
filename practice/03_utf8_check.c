#include "practice.h"

/*
 * 练习 03：UTF-8 位掩码合法性检测（专项巩固：位运算、移位、无符号字节边界）
 *
 * UTF-8 编码规则回顾：
 *   - 1 字节 (U+0000..U+007F)     : 0xxxxxxx                  -> (b0 & 0x80) == 0x00
 *   - 2 字节 (U+0080..U+07FF)     : 110xxxxx 10xxxxxx         -> (b0 & 0xE0) == 0xC0
 *   - 3 字节 (U+0800..U+FFFF)     : 1110xxxx 10xxxxxx x2      -> (b0 & 0xF0) == 0xE0
 *   - 4 字节 (U+10000..U+10FFFF)  : 11110xxx 10xxxxxx x3      -> (b0 & 0xF8) == 0xF0
 *   - 续字节检查                  : (bn & 0xC0) == 0x80
 *
 * 必须拦截的非法边界：
 *   1. 截断序列：比如 3 字节首字节出现在缓冲区倒数第 1/2 字节（先检查 i + step <= len 再读后续字节！）
 *   2. 过长编码（Overlong）：例如用 2 字节表示 ASCII '/' (0xC0 0xAF)，解码后码点 < 0x80 必须判非法
 *   3. UTF-16 代理区：0xD800 <= cp <= 0xDFFF 必须判非法
 *   4. 超出 Unicode 上限：cp > 0x10FFFF 必须判非法
 *   5. 空输入 len == 0 视为合法 UTF-8，码点数为 0（注意 buf 可能为空且 out_codepoints 可能为 NULL）
 */
int practice_utf8_validate(const unsigned char *buf, size_t len, size_t *out_codepoints) {
    /* TODO: 删除下方占位代码，完成 UTF-8 位掩码检测与码点计数 */
    (void)buf;
    (void)len;
    (void)out_codepoints;
    return 0;
}
