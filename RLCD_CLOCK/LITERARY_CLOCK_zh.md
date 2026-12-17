# 文学钟（Literary Clock）说明

在原有天气时钟固件基础上新增的第 9 个工作页：**文学钟**。
它把当前分钟对应的英文引文排成整屏文字，并把句中的时间短语包在黑色胶囊/椭圆底里。

## 1. 显示效果

- **白底**，正文为 **PT Sans 黑色无衬线（黑体）**，时间短语用 **黑色椭圆/胶囊底 + 白色粗体字**。
- 根据引文长度自动选择 30 / 26 / 22px 字号，正文块垂直居中，尽量填满 400×300 屏幕。
- 右下角小字显示 `书名, 作者`。
- 最多 8 行；超长引文自动截断并加 `...`。
- 面板是 1-bit 单色 RLCD，白底黑字是它最清晰、最省电的显示方式。

## 2. SD 卡数据

TF 卡使用 **FAT32**，根目录下建立 `lit` 或 `lit_quotes` 文件夹：

```text
/sdcard/
├── lit/
│   ├── 0000.json
│   ├── ...
│   └── 2359.json
└── lit_quotes/          （同样支持）
```

文件名是 24 小时制的 `HHMM.json`，例如 `1058.json` 对应 10:58。
也兼容 `/sdcard/lit_sdcard/` 或直接放在 `/sdcard/` 根目录。

每个文件是一个 JSON 数组，可以放 1 条或多条：

```json
[
  {
    "prefix": "It was",
    "quote": "two minutes to eleven",
    "suffix": "when he walked up to the ticket window...",
    "title": "The Sky Trail",
    "author": "Graham M. Dean"
  }
]
```

- `quote`：时间短语，黑色椭圆底 + 白字；
- `suffix` 以 `,`、`.` 开头时，固件不会额外加空格；
- `quote` 为空时，会按当前时间在正文中自动查找并高亮。

没有 SD 卡或对应分钟没有文件时，页面仍会显示：

```text
It was two minutes to eleven.
```

## 3. SD 卡挂载（重要）

固件现在会：

1. 启动时尝试挂载；
2. 失败后每 5 秒自动重试，**支持上电后再插入卡**；
3. 自动轮换 `slot 1 / slot 0` 和 `20MHz / 10MHz` 四种组合；
4. 串口日志会打印具体失败原因和提示。

正常日志：

```text
sd card mounted: SD32G slot=1 freq=20000 30436 MB
```

失败日志示例：

```text
sd card mount failed (attempt=1 slot=1 freq=20000): ESP_FAIL
sd card still unavailable; check FAT32 formatting (exFAT is not supported) and card contact
```

注意：

- **必须是 FAT32**，ESP-IDF 的 FATFS 不支持 exFAT；64GB 以上卡在 Windows 下常被格式化为 exFAT，需要用工具格成 FAT32。
- 卡要在开机前插好，或开机后等 5 秒让固件自动重试。
- 如果一直失败，先换一张 32GB 以下、FAT32、MBR 分区的卡测试。

## 4. 启用与排序

- 默认第 9 页，位于“聚合时钟”之后，默认启用。
- 设置 → 显示 → 页面开关：可关闭/开启“文学钟”。
- 设置 → 显示 → 页面顺序：可调整位置。
- 旧版本升级时页面开关/顺序会自动迁移。

## 5. 构建与烧录

```sh
cd RLCD_CLOCK
idf.py build
idf.py -p COM5 flash monitor
```

工程已经带好 `sdkconfig`，**不要执行 `idf.py set-target`**：它会用
`sdkconfig.defaults` 重置配置，丢失聚合时钟需要的 Montserrat 48 字体等选项。

## 6. 字体

新增字体由 **PT Sans**（ParaType，SIL Open Font License 1.1）转换为 LVGL
1-bit 点阵字体：

- `main/assets/lit_sans_30.c` / `lit_sans_bold_30.c`
- `main/assets/lit_sans_26.c` / `lit_sans_bold_26.c`
- `main/assets/lit_sans_22.c` / `lit_sans_bold_22.c`
- `main/assets/lit_sans_12.c`（出处小字）

许可证见 `main/assets/LICENSE_PTSANS`。
