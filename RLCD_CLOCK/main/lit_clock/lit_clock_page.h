// 文学钟页面：深色底、衬线字体、时间短语加粗，正文用棋盘抖动模拟灰色。
#pragma once

#include <time.h>

void build_literary_clock_page();
bool update_literary_clock_page(const struct tm &local);
void clear_literary_clock_object_refs();
