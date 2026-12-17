# ESP32-S3-RLCD-4.2-litclock
基于微雪esp32 s3 rlcd的文学时钟


![demo](./preview/preview_v171_0822.png)


# 文学钟固件交付包（基于 1.6.25）

这是基于[wickenzh的ESP32-S3 RLCD 4.2 天气时钟 1.6.25版本](https://github.com/wickenzh/ESP32-S3-RLCD-4.2/)上添加修改的文学时钟，全程用DeepSeek修改。

## 文件

| 文件 | 用途 |
| --- | --- |
| `lit_clock_v1.7.1_merged.bin` | 16MB 合并镜像，从 0x0 整片烧录 |
| `preview_1058.png` | 10:58 示例效果（`two minutes to eleven` 加粗） |
| `preview_0822.png` | 08:22 示例效果（自动识别 `twenty-two minutes past eight`） |
| `lit/*.json` | json文本数据，可直接拷到 SD 卡 |

## 烧录

整片烧录（推荐，会覆盖分区表和语音模型）：

```sh
esptool.py --chip esp32s3 -p COMx -b 460800 write_flash 0x0 weather_clock_v1.7.0_merged.bin
```

其中**COMx**中的**x**为具体端口。

或者解压源码后：

```sh
cd RLCD_CLOCK
idf.py build
idf.py -p COMx flash monitor
```

工程自带 `sdkconfig`，不要运行 `idf.py set-target`（会重置配置并丢失
Montserrat 48 等已有选项）。

只写 App（保留现有分区/NVS）：

```sh
esptool.py --chip esp32s3 -p COMx -b 460800 write_flash 0x20000 weather_clock_v1.7.0.bin
```

## SD 卡

FAT32，上电前插入。任选一种目录：

```text
/sdcard/lit/1058.json
/sdcard/lit_sdcard/1058.json
/sdcard/lit_quotes/1058.json
/sdcard/1058.json
```

文件名 = 24 小时制 `HHMM.json`。示例：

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

`quote` 为空时，固件会自动在正文中查找与当前时间一致的时间短语并加粗。
没有 SD 卡时仍会显示 `It was two minutes to eleven.` 这样的 past/to 文字时钟。

## 显示说明

- 新增第 9 页“文学钟”，默认启用，位于“聚合时钟”之后。
- 设置 → 显示 → 页面开关 / 页面顺序 可调整。
- 面板是 1-bit 单色 RLCD：无法显示参考图中的黄色和灰色。
  - 时间短语：PT Serif Bold 纯白加粗；
  - 其余正文：50% 棋盘抖动模拟灰色；
  - 出处小字：纯白 12px。
- 想改成全白正文：把 `main/lit_clock/lit_clock_page.cpp` 的
  `kDitherRegularText` 改为 `false`。

详细说明见源码包内 `RLCD_CLOCK/LITERARY_CLOCK_zh.md`。

## 已验证

- ESP-IDF v5.5.6（工程要求 v5.5.3+）完整编译通过。
- 交付源码包重新解压后的干净构建通过。
- 未连接实机，显示效果按 400×300、相同字体/布局/抖动规则生成预览。
