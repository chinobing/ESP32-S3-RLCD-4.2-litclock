// 文学钟数据模型：从 TF 卡读取 HHMM.json 引文，并生成 past/to 时间短语。
#pragma once

#include <stddef.h>
#include <time.h>

namespace lit_clock {

// 字段上限按单屏 8 行排版与 SD 卡实际文件大小选取。
inline constexpr int kPrefixMax = 64;
inline constexpr int kQuoteMax = 160;
inline constexpr int kSuffixMax = 352;
inline constexpr int kTitleMax = 48;
inline constexpr int kAuthorMax = 48;

struct Quote {
    char prefix[kPrefixMax];
    char quote[kQuoteMax];
    char suffix[kSuffixMax];
    char title[kTitleMax];
    char author[kAuthorMax];
};

// 读取 /sdcard/lit/HHMM.json 中与当前分钟对应的一条引文。
// quote 字段为空或明显是整句正文时，由调用方在正文中自动定位时间短语。
bool load_quote(const struct tm &local, Quote *out);

// 生成 "two minutes to eleven" 这类 12 小时制短语。
void format_time_phrase(int hour24, int minute, char *out, size_t out_len);

// 在整段正文中查找与当前时间一致的时间短语，返回字节区间。
bool find_time_phrase(const char *text,
                      int hour24,
                      int minute,
                      int *start,
                      int *end);

} // namespace lit_clock
