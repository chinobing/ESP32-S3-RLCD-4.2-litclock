// 挂载板载 TF 卡，供文学钟读取 HHMM.json 引文数据。
#pragma once

namespace sd_card {

// 启动时尝试挂载一次。
bool init();

// 已挂载时返回 true；否则按 5 秒间隔重试，支持运行中插卡。
bool poll();

bool mounted();

} // namespace sd_card
