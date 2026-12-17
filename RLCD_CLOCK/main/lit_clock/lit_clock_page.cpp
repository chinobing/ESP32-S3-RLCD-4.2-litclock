// 文学钟页面：白底、黑色无衬线正文，时间短语用黑色胶囊/椭圆底 + 白字。
#include "lit_clock_page.h"

#include "app_display_config.h"
#include "app_metadata.h"
#include "lit_quote.h"
#include "sd_card.h"
#include "ui_canvas_primitives.h"
#include "ui_fonts.h"
#include "ui_page_state.h"
#include "work_page_ids.h"

#include <esp_log.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

#define LIT_CANVAS_CREATE_FAILED_LOG "literary clock canvas create failed"
#define LIT_CANVAS_BUFFER_FAILED_LOG "literary clock canvas buffer failed"

constexpr int kCanvasWidth = kDisplayWidth;
constexpr int kCanvasHeight = kDisplayHeight;
constexpr int kMarginX = 16;
constexpr int kTextTop = 10;
constexpr int kTextBottom = 266;
constexpr int kBodyWidth = kCanvasWidth - kMarginX * 2;
constexpr int kFooterTop = 280;
constexpr int kFooterY = 291;
constexpr int kBodyMaxChars = 640;
constexpr int kWordMax = 128;
constexpr int kLineMax = 10;
constexpr int kWordBufferSize = 80;
constexpr int kFooterMaxChars = 128;
constexpr int kPillPadX = 4;
constexpr int kPillPadY = 2;
constexpr int kQuoteGap = 4;

struct TextStyle {
    int line_height;
    const lv_font_t *regular;
    const lv_font_t *bold;
};

constexpr TextStyle kStyles[] = {
    {40, &lit_sans_30, &lit_sans_bold_30},
    {36, &lit_sans_26, &lit_sans_bold_26},
    {32, &lit_sans_22, &lit_sans_bold_22},
};

struct Word {
    int start;
    int len;
    bool bold;
    int x;
    int width;
};

struct Line {
    int first;
    int count;
    int quote_x1;
    int quote_x2;
};

lv_obj_t *s_canvas = nullptr;
lv_color_t *s_canvas_buffer = nullptr;
int s_last_minute_key = -1;

Word s_words[kWordMax];
Line s_lines[kLineMax];

int text_width(const char *text, int len, const lv_font_t *font)
{
    if (!text || len <= 0 || !font) {
        return 0;
    }
    return lv_txt_get_width(text, static_cast<uint32_t>(len), font, 0,
                            LV_TEXT_FLAG_NONE);
}

void append_text(char *dst, int *pos, const char *src)
{
    if (!dst || !pos || !src || *pos >= kBodyMaxChars - 1) {
        return;
    }
    while (*src && *pos < kBodyMaxChars - 1) {
        dst[(*pos)++] = *src++;
    }
    dst[*pos] = '\0';
}

bool suffix_starts_with_punctuation(const char *text)
{
    if (!text || text[0] == '\0') {
        return false;
    }
    return strchr(",.;:!?)]}", text[0]) != nullptr;
}

void capitalize_body(char *body)
{
    for (char *p = body; *p; ++p) {
        if (*p >= 'a' && *p <= 'z') {
            *p = static_cast<char>(*p - 'a' + 'A');
        }
        if ((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9')) {
            return;
        }
    }
}

int build_body(const struct tm &local,
               const lit_clock::Quote &quote,
               bool have_quote,
               char *body,
               int *bold_start,
               int *bold_end)
{
    int pos = 0;
    body[0] = '\0';
    *bold_start = -1;
    *bold_end = -1;

    if (!have_quote) {
        char phrase[96] = {};
        lit_clock::format_time_phrase(local.tm_hour, local.tm_min, phrase, sizeof(phrase));
        pos = snprintf(body, kBodyMaxChars, "It was %s.", phrase);
        *bold_start = 7;
        *bold_end = 7 + static_cast<int>(strlen(phrase));
        return pos;
    }

    if (quote.prefix[0] != '\0') {
        append_text(body, &pos, quote.prefix);
        if (quote.quote[0] != '\0' || quote.suffix[0] != '\0') {
            append_text(body, &pos, " ");
        }
    }
    if (quote.quote[0] != '\0') {
        *bold_start = pos;
        append_text(body, &pos, quote.quote);
        *bold_end = pos;
        if (quote.suffix[0] != '\0' && !suffix_starts_with_punctuation(quote.suffix)) {
            append_text(body, &pos, " ");
        }
    }
    if (quote.suffix[0] != '\0') {
        append_text(body, &pos, quote.suffix);
    }

    capitalize_body(body);

    if (*bold_start < 0 || *bold_end <= *bold_start) {
        int start = 0;
        int end = 0;
        if (lit_clock::find_time_phrase(body, local.tm_hour, local.tm_min, &start, &end)) {
            *bold_start = start;
            *bold_end = end;
        }
    }
    return pos;
}

int tokenize_words(const char *body, int length, int bold_start, int bold_end)
{
    int count = 0;
    int i = 0;
    while (i < length && count < kWordMax) {
        while (i < length && body[i] == ' ') {
            ++i;
        }
        if (i >= length) {
            break;
        }
        const int start = i;
        while (i < length && body[i] != ' ') {
            ++i;
        }
        Word &word = s_words[count++];
        word.start = start;
        word.len = i - start;
        word.bold = bold_start >= 0 && start >= bold_start && start < bold_end;
        word.x = 0;
        word.width = 0;
    }
    return count;
}

int wrap_words(const char *body, int word_count, const TextStyle &style, bool *truncated)
{
    *truncated = false;
    int line = 0;
    int x = 0;
    int line_words = 0;
    s_lines[0] = {0, 0, -1, -1};
    const int space_width = text_width(" ", 1, style.regular);
    const int max_lines = (kTextBottom - kTextTop) / style.line_height;

    for (int i = 0; i < word_count; ++i) {
        Word &word = s_words[i];
        word.width = text_width(body + word.start,
                                word.len,
                                word.bold ? style.bold : style.regular);
        const int gap = line_words > 0
                            ? space_width + (i > 0 && word.bold != s_words[i - 1].bold
                                                 ? kQuoteGap
                                                 : 0)
                            : 0;
        if (line_words > 0 && x + gap + word.width > kBodyWidth) {
            s_lines[line].count = line_words;
            if (line + 1 >= max_lines) {
                *truncated = true;
                break;
            }
            ++line;
            s_lines[line] = {i, 0, -1, -1};
            x = 0;
            line_words = 0;
        }
        word.x = kMarginX + x + (line_words > 0 ? space_width +
                                                    (i > 0 && word.bold != s_words[i - 1].bold
                                                         ? kQuoteGap
                                                         : 0)
                                                : 0);
        x = word.x - kMarginX + word.width;
        ++line_words;
    }
    s_lines[line].count = line_words;

    if (*truncated) {
        const int ellipsis_width = text_width("...", 3, style.regular);
        while (line_words > 0) {
            const Word &last = s_words[s_lines[line].first + line_words - 1];
            const int end = last.x + last.width;
            if (end + space_width + ellipsis_width <= kMarginX + kBodyWidth) {
                break;
            }
            --line_words;
        }
        s_lines[line].count = line_words;
    }
    return line + 1;
}

void fill_capsule(int x1, int y1, int x2, int y2)
{
    if (!s_canvas_buffer || x2 < x1 || y2 < y1) {
        return;
    }
    if (x1 < 0) {
        x1 = 0;
    }
    if (y1 < 0) {
        y1 = 0;
    }
    if (x2 > kCanvasWidth - 1) {
        x2 = kCanvasWidth - 1;
    }
    if (y2 > kCanvasHeight - 1) {
        y2 = kCanvasHeight - 1;
    }
    const int height = y2 - y1 + 1;
    int radius = height / 2;
    const int half_width = (x2 - x1 + 1) / 2;
    if (radius > half_width) {
        radius = half_width;
    }
    for (int y = y1; y <= y2; ++y) {
        int dy = 0;
        if (y < y1 + radius) {
            dy = (y1 + radius) - y;
        } else if (y > y2 - radius) {
            dy = y - (y2 - radius);
        }
        int inset = 0;
        if (dy > 0) {
            const int r2 = radius * radius - dy * dy;
            inset = radius - static_cast<int>(sqrtf(static_cast<float>(r2)));
        }
        const int left = x1 + inset;
        const int right = x2 - inset;
        for (int x = left; x <= right; ++x) {
            s_canvas_buffer[y * kCanvasWidth + x].full = 0;
        }
    }
}

void draw_pills(int line_count, const TextStyle &style)
{
    for (int line = 0; line < line_count; ++line) {
        int quote_x1 = -1;
        int quote_x2 = -1;
        for (int i = 0; i < s_lines[line].count; ++i) {
            const Word &word = s_words[s_lines[line].first + i];
            if (!word.bold) {
                continue;
            }
            if (quote_x1 < 0 || word.x < quote_x1) {
                quote_x1 = word.x;
            }
            const int right = word.x + word.width;
            if (right > quote_x2) {
                quote_x2 = right;
            }
        }
        s_lines[line].quote_x1 = quote_x1;
        s_lines[line].quote_x2 = quote_x2;
        if (quote_x1 < 0) {
            continue;
        }
        const int line_top = kTextTop + (kTextBottom - kTextTop -
                                         line_count * style.line_height) / 2 +
                             line * style.line_height;
        const int y1 = line_top + kPillPadY;
        const int y2 = line_top + style.line_height - kPillPadY - 1;
        int x1 = quote_x1 - kPillPadX;
        int x2 = quote_x2 + kPillPadX;
        if (x1 < 4) {
            x1 = 4;
        }
        if (x2 > kCanvasWidth - 8) {
            x2 = kCanvasWidth - 8;
        }
        fill_capsule(x1, y1, x2, y2);
    }
}

void draw_words(const char *body, int line_count, const TextStyle &style)
{
    for (int line = 0; line < line_count; ++line) {
        const int line_top = kTextTop + (kTextBottom - kTextTop -
                                         line_count * style.line_height) / 2 +
                             line * style.line_height;
        for (int i = 0; i < s_lines[line].count; ++i) {
            const Word &word = s_words[s_lines[line].first + i];
            char text[kWordBufferSize] = {};
            int len = word.len;
            if (len > kWordBufferSize - 1) {
                len = kWordBufferSize - 1;
            }
            memcpy(text, body + word.start, static_cast<size_t>(len));
            text[len] = '\0';

            const lv_font_t *font = word.bold ? style.bold : style.regular;
            lv_draw_label_dsc_t dsc;
            lv_draw_label_dsc_init(&dsc);
            dsc.color = word.bold ? lv_color_white() : lv_color_black();
            dsc.font = font;
            dsc.align = LV_TEXT_ALIGN_LEFT;

            const int top = line_top + (style.line_height - font->line_height) / 2;
            lv_canvas_draw_text(s_canvas, word.x, top, kCanvasWidth - word.x, &dsc, text);
        }
    }
}

void draw_footer(const lit_clock::Quote &quote, bool have_quote)
{
    char credit[kFooterMaxChars] = {};
    if (have_quote && quote.title[0] != '\0' && quote.author[0] != '\0') {
        snprintf(credit, sizeof(credit), "%s, %s", quote.title, quote.author);
    } else if (have_quote && quote.author[0] != '\0') {
        snprintf(credit, sizeof(credit), "%s", quote.author);
    } else if (have_quote && quote.title[0] != '\0') {
        snprintf(credit, sizeof(credit), "%s", quote.title);
    } else {
        snprintf(credit, sizeof(credit), "Literary Clock");
    }

    int len = static_cast<int>(strlen(credit));
    if (len > 3 && text_width(credit, len, &lit_sans_12) > kBodyWidth) {
        const int ellipsis_width = text_width("...", 3, &lit_sans_12);
        while (len > 3 &&
               text_width(credit, len, &lit_sans_12) + ellipsis_width > kBodyWidth) {
            --len;
        }
        credit[len - 3] = '.';
        credit[len - 2] = '.';
        credit[len - 1] = '.';
        credit[len] = '\0';
    }

    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.color = lv_color_black();
    dsc.font = &lit_sans_12;
    dsc.align = LV_TEXT_ALIGN_LEFT;
    lv_canvas_draw_text(s_canvas, kMarginX, kFooterTop, kBodyWidth, &dsc, credit);
}

void draw_page(const struct tm &local)
{
    if (!s_canvas) {
        return;
    }
    lv_canvas_fill_bg(s_canvas, lv_color_white(), LV_OPA_COVER);

    lit_clock::Quote quote = {};
    const bool have_quote = lit_clock::load_quote(local, &quote);

    char body[kBodyMaxChars] = {};
    int bold_start = -1;
    int bold_end = -1;
    const int length = build_body(local, quote, have_quote, body,
                                  &bold_start, &bold_end);
    const int word_count = tokenize_words(body, length, bold_start, bold_end);

    TextStyle style = kStyles[sizeof(kStyles) / sizeof(kStyles[0]) - 1];
    int line_count = 0;
    bool truncated = false;
    for (const TextStyle &candidate : kStyles) {
        const int lines = wrap_words(body, word_count, candidate, &truncated);
        if (!truncated) {
            style = candidate;
            line_count = lines;
            break;
        }
    }
    if (line_count == 0) {
        line_count = wrap_words(body, word_count, style, &truncated);
    }

    draw_pills(line_count, style);
    draw_words(body, line_count, style);
    draw_footer(quote, have_quote);
    lv_obj_invalidate(s_canvas);
}

bool ensure_canvas(lv_obj_t *root)
{
    if (!root) {
        return false;
    }
    if (!s_canvas_buffer) {
        s_canvas_buffer = alloc_canvas_buffer(kCanvasWidth, kCanvasHeight);
    }
    if (!s_canvas_buffer) {
        ESP_LOGW(TAG, "%s", LIT_CANVAS_BUFFER_FAILED_LOG);
        return false;
    }
    if (!s_canvas) {
        s_canvas = lv_canvas_create(root);
        if (!s_canvas) {
            ESP_LOGW(TAG, "%s", LIT_CANVAS_CREATE_FAILED_LOG);
            return false;
        }
        configure_canvas_base(s_canvas, s_canvas_buffer, 0, 0,
                              kCanvasWidth, kCanvasHeight);
        lv_canvas_fill_bg(s_canvas, lv_color_white(), LV_OPA_COVER);
        s_last_minute_key = -1;
    }
    return true;
}

} // namespace

void build_literary_clock_page()
{
    lv_obj_t *existing_root = work_page_root(kWorkPageLiteraryClock);
    if (existing_root) {
        ensure_canvas(existing_root);
        return;
    }
    lv_obj_t *root = create_page_root();
    if (!root) {
        return;
    }
    lv_obj_set_style_bg_color(root, lv_color_white(), LV_PART_MAIN);
    set_work_page_root(kWorkPageLiteraryClock, root);
    ensure_canvas(root);
    lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);
}

bool update_literary_clock_page(const struct tm &local)
{
    build_literary_clock_page();
    if (!s_canvas) {
        return false;
    }
    const bool was_mounted = sd_card::mounted();
    const bool mounted_now = sd_card::poll();
    const bool mount_became_ready = mounted_now && !was_mounted;
    const int minute_key = local.tm_hour * 60 + local.tm_min;
    if (!mount_became_ready && minute_key == s_last_minute_key) {
        return false;
    }
    s_last_minute_key = minute_key;
    draw_page(local);
    return true;
}

void clear_literary_clock_object_refs()
{
    s_canvas = nullptr;
    s_last_minute_key = -1;
}
