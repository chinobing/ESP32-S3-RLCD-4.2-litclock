// 解析文学钟引文 JSON，并生成/匹配 past-to 时间短语。
#include "lit_quote.h"

#include "app_metadata.h"
#include "cJSON.h"
#include "sd_card.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <esp_log.h>

namespace lit_clock {
namespace {

#define LIT_QUOTE_PARSE_FAILED_FORMAT "lit quote parse failed: %s"
#define LIT_QUOTE_EMPTY_FORMAT "lit quote has no fields: %s"
#define LIT_QUOTE_MISSING_FORMAT "lit quote: no JSON for %02d:%02d"
#define LIT_QUOTE_LOADED_FORMAT "lit quote loaded: %s (%s / %s)"
#define LIT_QUOTE_FOLDER_FORMAT "lit quote folder: %s"

constexpr size_t kFileReadMax = 4096;
constexpr int kCandidateMax = 40;
constexpr int kCandidateLen = 64;
constexpr int kTextLowerMax = 1024;
constexpr int kMaxQuoteWords = 10;

char s_candidates[kCandidateMax][kCandidateLen];
char s_lower_text[kTextLowerMax];

const char *const kOnes[] = {"zero", "one", "two", "three", "four",
                             "five", "six", "seven", "eight", "nine",
                             "ten", "eleven", "twelve", "thirteen",
                             "fourteen", "fifteen", "sixteen", "seventeen",
                             "eighteen", "nineteen"};
const char *const kTens[] = {"twenty", "thirty", "forty", "fifty"};

void copy_field(char *dst, size_t dst_len, const cJSON *item)
{
    if (!dst || dst_len == 0) {
        return;
    }
    dst[0] = '\0';
    const char *src = cJSON_GetStringValue(item);
    if (!src) {
        return;
    }
    while (*src == ' ' || *src == '\t' || *src == '\n' || *src == '\r') {
        ++src;
    }
    size_t len = strnlen(src, dst_len - 1);
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' ||
                       src[len - 1] == '\n' || src[len - 1] == '\r')) {
        --len;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

int count_words(const char *text)
{
    int words = 0;
    bool in_word = false;
    for (const char *p = text; *p; ++p) {
        const bool space = (*p == ' ' || *p == '\n' || *p == '\t');
        if (!space && !in_word) {
            ++words;
            in_word = true;
        } else if (space) {
            in_word = false;
        }
    }
    return words;
}

void cardinal(int value, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return;
    }
    if (value < 0) {
        value = 0;
    }
    if (value < 20) {
        snprintf(out, out_len, "%s", kOnes[value]);
        return;
    }
    const int unit = value % 10;
    if (unit == 0) {
        snprintf(out, out_len, "%s", kTens[value / 10 - 2]);
        return;
    }
    snprintf(out, out_len, "%s-%s", kTens[value / 10 - 2], kOnes[unit]);
}

const char *hour_word(int hour12)
{
    if (hour12 < 1 || hour12 > 12) {
        return kOnes[12];
    }
    return kOnes[hour12];
}

void add_candidate(char candidates[][kCandidateLen], int *count, const char *text)
{
    if (!candidates || !count || !text || text[0] == '\0') {
        return;
    }
    if (*count >= kCandidateMax) {
        return;
    }
    for (int i = 0; i < *count; ++i) {
        if (strcmp(candidates[i], text) == 0) {
            return;
        }
    }
    snprintf(candidates[*count], kCandidateLen, "%s", text);
    ++(*count);
}

void add_replacement(char candidates[][kCandidateLen],
                     int *count,
                     const char *base,
                     const char *needle,
                     const char *replacement)
{
    const char *hit = strstr(base, needle);
    if (!hit) {
        return;
    }
    char out[kCandidateLen] = {};
    snprintf(out,
             sizeof(out),
             "%.*s%s%s",
             static_cast<int>(hit - base),
             base,
             replacement,
             hit + strlen(needle));
    add_candidate(candidates, count, out);
}

void add_phrase_variants(char candidates[][kCandidateLen],
                         int *count,
                         const char *phrase)
{
    add_candidate(candidates, count, phrase);

    char short_phrase[kCandidateLen] = {};
    const char *minutes = strstr(phrase, " minutes ");
    const char *base = phrase;
    if (minutes) {
        snprintf(short_phrase,
                 sizeof(short_phrase),
                 "%.*s%s",
                 static_cast<int>(minutes - phrase),
                 phrase,
                 minutes + strlen(" minutes "));
        add_candidate(candidates, count, short_phrase);
        base = short_phrase;
    }
    add_replacement(candidates, count, base, " past ", " after ");
    add_replacement(candidates, count, base, " to ", " before ");
    add_replacement(candidates, count, base, "quarter past ", "quarter-past ");
    add_replacement(candidates, count, base, "half past ", "half-past ");
    add_replacement(candidates, count, base, "quarter to ", "quarter-to ");
}

void add_digital_candidates(char candidates[][kCandidateLen],
                            int *count,
                            int hour24,
                            int minute)
{
    int hour12 = hour24 % 12;
    if (hour12 == 0) {
        hour12 = 12;
    }
    char text[kCandidateLen] = {};
    snprintf(text, sizeof(text), "%d:%02d", hour12, minute);
    add_candidate(candidates, count, text);
    snprintf(text, sizeof(text), "%02d:%02d", hour24, minute);
    add_candidate(candidates, count, text);
    snprintf(text, sizeof(text), "%d.%02d", hour12, minute);
    add_candidate(candidates, count, text);
}

void build_candidates(int hour24, int minute, char candidates[][kCandidateLen], int *count)
{
    *count = 0;
    int hour12 = hour24 % 12;
    if (hour12 == 0) {
        hour12 = 12;
    }

    char phrase[kCandidateLen] = {};
    format_time_phrase(hour24, minute, phrase, sizeof(phrase));
    add_phrase_variants(candidates, count, phrase);
    add_digital_candidates(candidates, count, hour24, minute);

    if (minute < 30 && (hour24 == 0 || hour24 == 12)) {
        const char *day_part = hour24 == 0 ? "midnight" : "noon";
        add_replacement(candidates, count, phrase, "twelve", day_part);
    }

    if (minute == 45) {
        const char *next_hour = hour_word((hour24 + 1) % 12 == 0 ? 12 : (hour24 + 1) % 12);
        char text[kCandidateLen] = {};
        snprintf(text, sizeof(text), "quarter of %s", next_hour);
        add_candidate(candidates, count, text);
        snprintf(text, sizeof(text), "quarter before %s", next_hour);
        add_candidate(candidates, count, text);
    }

    if (minute == 30 && hour24 == 0) {
        add_candidate(candidates, count, "half past midnight");
        add_candidate(candidates, count, "half after midnight");
        add_candidate(candidates, count, "half-hour after midnight");
        add_candidate(candidates, count, "half hour after midnight");
    }
    if (minute == 30 && hour24 == 12) {
        add_candidate(candidates, count, "half past noon");
        add_candidate(candidates, count, "half after noon");
    }

    if (minute == 0) {
        char text[kCandidateLen] = {};
        snprintf(text, sizeof(text), "%s oclock", hour_word(hour12));
        add_candidate(candidates, count, text);
        snprintf(text, sizeof(text), "%s o\xE2\x80\x99" "clock", hour_word(hour12));
        add_candidate(candidates, count, text);
        if (hour24 == 0) {
            add_candidate(candidates, count, "midnight");
        }
        if (hour24 == 12) {
            add_candidate(candidates, count, "noon");
        }
        return;
    }

    char number[kCandidateLen] = {};
    cardinal(minute, number, sizeof(number));
    char spoken[kCandidateLen] = {};
    snprintf(spoken, sizeof(spoken), "%s %s", hour_word(hour12), number);
    add_candidate(candidates, count, spoken);
    snprintf(spoken, sizeof(spoken), "%s-%s", hour_word(hour12), number);
    add_candidate(candidates, count, spoken);
    if (minute < 10) {
        snprintf(spoken, sizeof(spoken), "%s oh %s", hour_word(hour12), number);
        add_candidate(candidates, count, spoken);
        snprintf(spoken, sizeof(spoken), "%s-oh-%s", hour_word(hour12), number);
        add_candidate(candidates, count, spoken);
    }

    if (minute > 30) {
        snprintf(spoken, sizeof(spoken), "%s minutes past %s", number, hour_word(hour12));
        add_candidate(candidates, count, spoken);
        snprintf(spoken, sizeof(spoken), "%s past %s", number, hour_word(hour12));
        add_candidate(candidates, count, spoken);
        snprintf(spoken, sizeof(spoken), "%s minutes after %s", number, hour_word(hour12));
        add_candidate(candidates, count, spoken);
        if (hour24 == 0 || hour24 == 12) {
            const char *day_part = hour24 == 0 ? "midnight" : "noon";
            snprintf(spoken, sizeof(spoken), "%s minutes past %s", number, day_part);
            add_candidate(candidates, count, spoken);
            snprintf(spoken, sizeof(spoken), "%s past %s", number, day_part);
            add_candidate(candidates, count, spoken);
        }
    }
}

bool word_boundary_ok(const char *text, const char *hit, size_t len)
{
    if (hit > text) {
        const unsigned char before = static_cast<unsigned char>(hit[-1]);
        if (isalnum(before)) {
            return false;
        }
    }
    const unsigned char after = static_cast<unsigned char>(hit[len]);
    return after == '\0' || !isalnum(after);
}

void ascii_lower(char *dst, size_t dst_len, const char *src)
{
    if (!dst || dst_len == 0) {
        return;
    }
    size_t i = 0;
    for (; src && src[i] && i + 1 < dst_len; ++i) {
        const unsigned char c = static_cast<unsigned char>(src[i]);
        dst[i] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a')
                                        : static_cast<char>(c);
    }
    dst[i] = '\0';
}

bool read_quote_file(const char *path, char *buffer, size_t buffer_len)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        return false;
    }
    const size_t read = fread(buffer, 1, buffer_len - 1, file);
    fclose(file);
    buffer[read] = '\0';
    return read > 0;
}

} // namespace

void format_time_phrase(int hour24, int minute, char *out, size_t out_len)
{
    if (!out || out_len == 0) {
        return;
    }
    out[0] = '\0';
    int hour12 = hour24 % 12;
    if (hour12 == 0) {
        hour12 = 12;
    }
    int next12 = hour12 % 12 + 1;
    if (minute < 0) {
        minute = 0;
    } else if (minute > 59) {
        minute = 59;
    }

    if (minute == 0) {
        snprintf(out, out_len, "%s o'clock", hour_word(hour12));
    } else if (minute == 15) {
        snprintf(out, out_len, "quarter past %s", hour_word(hour12));
    } else if (minute == 30) {
        snprintf(out, out_len, "half past %s", hour_word(hour12));
    } else if (minute < 30) {
        char number[kCandidateLen] = {};
        cardinal(minute, number, sizeof(number));
        snprintf(out,
                 out_len,
                 "%s minute%s past %s",
                 number,
                 minute == 1 ? "" : "s",
                 hour_word(hour12));
    } else {
        const int remaining = 60 - minute;
        if (remaining == 15) {
            snprintf(out, out_len, "quarter to %s", hour_word(next12));
        } else {
            char number[kCandidateLen] = {};
            cardinal(remaining, number, sizeof(number));
            snprintf(out,
                     out_len,
                     "%s minute%s to %s",
                     number,
                     remaining == 1 ? "" : "s",
                     hour_word(next12));
        }
    }
}

bool find_time_phrase(const char *text,
                      int hour24,
                      int minute,
                      int *start,
                      int *end)
{
    if (start) {
        *start = 0;
    }
    if (end) {
        *end = 0;
    }
    if (!text || !start || !end || strlen(text) >= kTextLowerMax) {
        return false;
    }

    ascii_lower(s_lower_text, sizeof(s_lower_text), text);

    int count = 0;
    build_candidates(hour24, minute, s_candidates, &count);
    int best_start = 0;
    int best_len = 0;
    for (int i = 0; i < count; ++i) {
        char needle[kCandidateLen] = {};
        ascii_lower(needle, sizeof(needle), s_candidates[i]);
        if (needle[0] == '\0') {
            continue;
        }
        const char *hit = strstr(s_lower_text, needle);
        if (!hit) {
            continue;
        }
        const size_t len = strlen(needle);
        if (!word_boundary_ok(s_lower_text, hit, len)) {
            continue;
        }
        if (static_cast<int>(len) > best_len) {
            best_start = static_cast<int>(hit - s_lower_text);
            best_len = static_cast<int>(len);
        }
    }
    if (best_len == 0) {
        return false;
    }
    *start = best_start;
    *end = best_start + best_len;
    return true;
}

bool load_quote(const struct tm &local, Quote *out)
{
    if (!out) {
        return false;
    }
    *out = {};
    if (!sd_card::mounted()) {
        return false;
    }

    static char s_file_buffer[kFileReadMax];
    static char s_folder[96] = {};
    char path[128] = {};

    const char *const known_folders[] = {
        "/sdcard/lit",
        "/sdcard/lit_quotes",
        "/sdcard/lit_sdcard",
        "/sdcard/lit_quotes/lit",
        "/sdcard/lit/lit",
        "/sdcard/lit_sdcard/lit",
        "/sdcard/literary_quotes_1440/lit",
        "/sdcard/literary_quotes_1440",
        "/sdcard/lit_quotes/literary_quotes_1440/lit",
        "/sdcard/lit_quotes/literary_quotes_1440",
        "/sdcard/sdcard/lit_quotes",
        "/sdcard/sdcard/lit",
        "/sdcard/lit_sdcard/lit",
        "/sdcard",
    };

    char file_names[4][24] = {};
    snprintf(file_names[0], sizeof(file_names[0]), "%02d%02d.json",
             local.tm_hour, local.tm_min);
    snprintf(file_names[1], sizeof(file_names[1]), "%02d_%02d.json",
             local.tm_hour, local.tm_min);
    snprintf(file_names[2], sizeof(file_names[2]), "%02d-%02d.json",
             local.tm_hour, local.tm_min);
    snprintf(file_names[3], sizeof(file_names[3]), "%d-%d.json",
             local.tm_hour, local.tm_min);

    auto try_folder = [&](const char *folder) -> bool {
        if (!folder || folder[0] == '\0') {
            return false;
        }
        const size_t folder_len = strlen(folder);
        if (folder_len + 1 + sizeof(file_names[0]) + 1 >= sizeof(path)) {
            return false;
        }
        for (const auto &name : file_names) {
            memcpy(path, folder, folder_len);
            path[folder_len] = '/';
            const size_t name_len = strlen(name);
            memcpy(path + folder_len + 1, name, name_len + 1);
            struct stat st = {};
            if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
                const size_t copy_len = strlen(folder);
                if (copy_len < sizeof(s_folder)) {
                    memcpy(s_folder, folder, copy_len + 1);
                }
                return true;
            }
        }
        return false;
    };

    bool found = false;
    if (s_folder[0] != '\0') {
        found = try_folder(s_folder);
        if (!found) {
            s_folder[0] = '\0';
        }
    }
    if (!found) {
        for (const char *folder : known_folders) {
            if (try_folder(folder)) {
                found = true;
                ESP_LOGI(TAG, LIT_QUOTE_FOLDER_FORMAT, s_folder);
                break;
            }
        }
    }

    // 常见目录按优先级尝试，覆盖把 lit / lit_quotes / sdcard 文件夹
    // 整个拷进卡里的情况；全部失败时只打印一次缺失日志。
    if (!found) {
        ESP_LOGW(TAG, LIT_QUOTE_MISSING_FORMAT, local.tm_hour, local.tm_min);
        return false;
    }

    if (!read_quote_file(path, s_file_buffer, sizeof(s_file_buffer))) {
        s_folder[0] = '\0';
        return false;
    }

    cJSON *root = cJSON_ParseWithOpts(s_file_buffer, nullptr, false);
    if (!cJSON_IsArray(root)) {
        cJSON_Delete(root);
        ESP_LOGW(TAG, LIT_QUOTE_PARSE_FAILED_FORMAT, path);
        return false;
    }
    const int count = cJSON_GetArraySize(root);
    if (count <= 0) {
        cJSON_Delete(root);
        return false;
    }
    int pick = (local.tm_yday + local.tm_hour * 60 + local.tm_min) % count;
    if (pick < 0) {
        pick = 0;
    }
    cJSON *item = cJSON_GetArrayItem(root, pick);
    if (cJSON_IsObject(item)) {
        copy_field(out->prefix, sizeof(out->prefix),
                   cJSON_GetObjectItemCaseSensitive(item, "prefix"));
        copy_field(out->quote, sizeof(out->quote),
                   cJSON_GetObjectItemCaseSensitive(item, "quote"));
        copy_field(out->suffix, sizeof(out->suffix),
                   cJSON_GetObjectItemCaseSensitive(item, "suffix"));
        copy_field(out->title, sizeof(out->title),
                   cJSON_GetObjectItemCaseSensitive(item, "title"));
        copy_field(out->author, sizeof(out->author),
                   cJSON_GetObjectItemCaseSensitive(item, "author"));
    }
    cJSON_Delete(root);

    if (out->prefix[0] == '\0' && out->quote[0] == '\0' && out->suffix[0] == '\0') {
        ESP_LOGW(TAG, LIT_QUOTE_EMPTY_FORMAT, path);
        return false;
    }

    ESP_LOGI(TAG, LIT_QUOTE_LOADED_FORMAT, path, out->title, out->author);

    const bool quote_too_long =
        strlen(out->quote) >= 60 || count_words(out->quote) > kMaxQuoteWords;
    if (out->quote[0] != '\0' && quote_too_long) {
        // 兼容 v2 数据：quote 里存的是整句正文。把正文并入 suffix，保留原文。
        char merged[kSuffixMax] = {};
        size_t used = strnlen(out->quote, sizeof(merged) - 1);
        memcpy(merged, out->quote, used);
        if (out->suffix[0] != '\0' && used + 1 < sizeof(merged)) {
            merged[used++] = ' ';
            const size_t suffix_len =
                strnlen(out->suffix, sizeof(merged) - 1 - used);
            memcpy(merged + used, out->suffix, suffix_len);
            used += suffix_len;
        }
        merged[used] = '\0';
        memcpy(out->suffix, merged, used + 1);
        out->quote[0] = '\0';
    }
    if (out->prefix[0] == '\0' && out->quote[0] == '\0' && out->suffix[0] == '\0') {
        ESP_LOGW(TAG, LIT_QUOTE_EMPTY_FORMAT, path);
        return false;
    }
    return true;
}

} // namespace lit_clock

