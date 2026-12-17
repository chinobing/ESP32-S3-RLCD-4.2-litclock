// 使用 SDMMC 1-bit 模式挂载 TF 卡；引脚与官方 06_SD_Card 示例一致。
// 失败后会轮换 slot / 频率重试，支持上电后再插入卡片。
#include "sd_card.h"

#include "app_metadata.h"

#include <driver/sdmmc_host.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>

namespace sd_card {
namespace {

#define SD_CARD_MOUNT_FAILED_FORMAT \
    "sd card mount failed (attempt=%lu slot=%d freq=%d): %s"
#define SD_CARD_MOUNTED_FORMAT "sd card mounted: %.8s slot=%d freq=%d %llu MB"
#define SD_CARD_HINT_FORMAT \
    "sd card still unavailable; check FAT32 formatting (exFAT is not supported) and card contact"
#define SD_CARD_PIN_CLK 38
#define SD_CARD_PIN_CMD 21
#define SD_CARD_PIN_D0 39

constexpr const char *kMountPoint = "/sdcard";
constexpr int kMaxOpenFiles = 4;
constexpr size_t kAllocationUnitBytes = 16 * 1024;
constexpr int64_t kRetryIntervalUs = 5LL * 1000 * 1000;

struct MountConfig {
    int slot;
    int freq_khz;
};

// 官方示例默认 slot 1；有些板子/走线在 slot 0 或 10MHz 下更稳定。
constexpr MountConfig kMountConfigs[] = {
    {SDMMC_HOST_SLOT_1, 20000},
    {SDMMC_HOST_SLOT_0, 20000},
    {SDMMC_HOST_SLOT_1, 10000},
    {SDMMC_HOST_SLOT_0, 10000},
};

sdmmc_card_t *s_card = nullptr;
int64_t s_last_attempt_us = 0;
uint32_t s_attempt_count = 0;
size_t s_config_index = 0;

bool mount_with_config(const MountConfig &config)
{
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {};
    mount_config.format_if_mount_failed = false;
    mount_config.max_files = kMaxOpenFiles;
    mount_config.allocation_unit_size = kAllocationUnitBytes;

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = config.slot;
    host.max_freq_khz = config.freq_khz;

    sdmmc_slot_config_t slot_config = SDMMC_SLOT_CONFIG_DEFAULT();
    slot_config.width = 1;
    slot_config.clk = static_cast<gpio_num_t>(SD_CARD_PIN_CLK);
    slot_config.cmd = static_cast<gpio_num_t>(SD_CARD_PIN_CMD);
    slot_config.d0 = static_cast<gpio_num_t>(SD_CARD_PIN_D0);
    slot_config.flags = SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

    sdmmc_card_t *card = nullptr;
    const esp_err_t err = esp_vfs_fat_sdmmc_mount(kMountPoint,
                                                  &host,
                                                  &slot_config,
                                                  &mount_config,
                                                  &card);
    if (err != ESP_OK || card == nullptr) {
        ESP_LOGW(TAG,
                 SD_CARD_MOUNT_FAILED_FORMAT,
                 static_cast<unsigned long>(++s_attempt_count),
                 config.slot,
                 config.freq_khz,
                 esp_err_to_name(err));
        // esp_vfs_fat_sdmmc_mount() 的失败路径会自己 deinit host 并释放 card，
        // 这里只记录错误，下一轮可以直接换配置重试。
        return false;
    }

    s_card = card;
    const uint64_t bytes_per_sector = card->csd.sector_size;
    const uint64_t megabytes =
        (static_cast<uint64_t>(card->csd.capacity) * bytes_per_sector) /
        (1024ULL * 1024ULL);
    ESP_LOGI(TAG,
             SD_CARD_MOUNTED_FORMAT,
             card->cid.name,
             config.slot,
             config.freq_khz,
             static_cast<unsigned long long>(megabytes));
    return true;
}

bool attempt_mount()
{
    if (s_card != nullptr) {
        return true;
    }
    s_last_attempt_us = esp_timer_get_time();
    const MountConfig config = kMountConfigs[s_config_index];
    s_config_index = (s_config_index + 1) %
                     (sizeof(kMountConfigs) / sizeof(kMountConfigs[0]));
    return mount_with_config(config);
}

} // namespace

bool mounted()
{
    return s_card != nullptr;
}

bool init()
{
    if (s_card != nullptr) {
        return true;
    }
    return attempt_mount();
}

bool poll()
{
    if (s_card != nullptr) {
        return true;
    }
    const int64_t now_us = esp_timer_get_time();
    if (s_last_attempt_us != 0 && now_us - s_last_attempt_us < kRetryIntervalUs) {
        return false;
    }
    if (!attempt_mount()) {
        if (s_attempt_count <= 3) {
            ESP_LOGW(TAG, "%s", SD_CARD_HINT_FORMAT);
        }
        return false;
    }
    return true;
}

} // namespace sd_card
