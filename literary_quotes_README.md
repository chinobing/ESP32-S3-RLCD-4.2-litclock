# 文学钟 1440 分钟引文数据

共 **1440** 个 JSON 文件，按 24 小时制命名：`0000.json` ~ `2359.json`。
每个文件是一分钟对应的引文，固件会读取并显示，`quote` 字段加粗。

## 文件格式

```json
[
 {
  "prefix": "It was",
  "quote": "two minutes to eleven",
  "suffix": "when he walked up to the ticket window ...",
  "title": "The Sky Trail",
  "author": "Graham M. Dean"
 }
]
```

- `prefix`：时间短语前的引导语（可为空）
- `quote`：时间短语，固件加粗显示
- `suffix`：时间短语后的正文（以 `,`、`.` 开头时固件不会额外加空格）
- `title` / `author`：右下角出处

## 时间短语规则

| 分钟 | 写法 |
| --- | --- |
| 00 | `<hour> o'clock` |
| 15 | `quarter past <hour>` |
| 30 | `half past <hour>` |
| 45 | `quarter to <next hour>` |
| 1–29 | `<n> minutes past <hour>`（1 分钟用单数） |
| 31–59 | `<n> minutes to <next hour>`（1 分钟用单数） |

示例：

- `1058.json` → `two minutes to eleven`
- `0822.json` → `twenty-two minutes past eight`
- `0000.json` → `twelve o'clock`

## 内容来源

- `1058.json`、`0822.json` 使用你提供的示例/参考图原文，保留原书与作者。
- 其余 1438 条为**程序生成的原创微小说片段**（小时、场景、氛围、句式组合生成），
  书名与作者名为虚构，不对应真实作品或人物。
- 如要再分发这些文件，请自行确认示例引文的版权；其余生成内容可自由使用。

## 安装到 SD 卡

FAT32 卡，把 `lit` 文件夹整个复制到卡根目录：

```text
/sdcard/lit/0000.json
/sdcard/lit/0001.json
...
/sdcard/lit/2359.json
```

固件也支持 `/sdcard/lit_sdcard/`、`/sdcard/lit_quotes/` 或直接放在 `/sdcard/` 根目录。
文件名必须是 24 小时制的 `HHMM.json`。

## 校验结果

- 文件数：1440
- 所有文件 JSON 可解析，字段完整
- 所有 `quote` 与文件分钟的 past/to 短语一致
- 在 24px 字体、400×300 屏幕布局下，全部不超过 8 行
- 书名与作者名均唯一（1438 条生成内容 + 2 条示例）

## 预览

`previews/` 内为按固件 400×300 布局、相同字体/抖动规则生成的 2 倍预览图：

- `preview_0000.png`
- `preview_0822.png`
- `preview_1058.png`
- `preview_1230.png`
- `preview_2345.png`
