#include "update.h"
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp32s3/rom/rtc.h>
#include <esp_timer.h>
// The Arduino core would accept a new version before setup() even runs.
extern "C" bool verifyRollbackLater() { return true; }
namespace pda { namespace hal {
namespace {
#ifdef PDA_ROLLBACK_TEST
constexpr uint32_t giveUpMs = 60000; // tdeck_rollback_test: a version that is never confirmed.
#else
constexpr uint32_t giveUpMs = 600000;
#endif
class Slot : public UpdateTarget {
public:
    size_t capacity() override { const auto *next = esp_ota_get_next_update_partition(nullptr); return next ? next->size : 0; }
    bool begin(size_t) override {
        slot_ = esp_ota_get_next_update_partition(nullptr);
        // Erases as it goes: erasing 3 MB at once would stop the device for seconds.
        return slot_ && esp_ota_begin(slot_, OTA_WITH_SEQUENTIAL_WRITES, &handle_) == ESP_OK;
    }
    bool write(const uint8_t *data, size_t size) override { return esp_ota_write(handle_, data, size) == ESP_OK; }
    bool finish() override { return esp_ota_end(handle_) == ESP_OK && esp_ota_set_boot_partition(slot_) == ESP_OK; }
    void cancel() override { esp_ota_abort(handle_); }
private:
    const esp_partition_t *slot_ = nullptr; esp_ota_handle_t handle_ = 0;
};
Slot slot;
Updater *updater = nullptr;
Assets files;
bool pending = false;
esp_timer_handle_t guard = nullptr;
// A version still waiting for its confirmation at the next start is the bootloader's
// cue to go back: a plain reset is enough, whatever the rest of the system is doing.
// esp_ota_mark_app_invalid_rollback_and_reboot() left the device hung (28/12/2026).
void giveUp(void *) { software_reset(); }
}
bool assetsBegin() {
    const auto *partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, esp_partition_subtype_t(0x40), "assets");
    const void *data = nullptr; spi_flash_mmap_handle_t handle;
    if (!partition || esp_partition_mmap(partition, 0, partition->size, SPI_FLASH_MMAP_DATA, &data, &handle) != ESP_OK) return false;
    return files.open(static_cast<const uint8_t *>(data), partition->size);
}
const Assets &assets() { return files; }
void updateBegin(Updater &target) {
    esp_app_desc_t last = {}; const auto *bad = esp_ota_get_last_invalid_partition();
    if (bad && esp_ota_get_partition_description(bad, &last) != ESP_OK) last.version[0] = 0;
    updater = &target; target.begin(slot, esp_ota_get_app_description()->version, last.version);
    esp_ota_img_states_t state;
    pending = esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY;
    if (!pending) return;
    esp_timer_create_args_t args = {}; args.callback = giveUp; args.name = "update";
    if (esp_timer_create(&args, &guard) == ESP_OK) esp_timer_start_once(guard, (uint64_t(giveUpMs) + 30000) * 1000);
}
void updateConfirm() {
#ifndef PDA_ROLLBACK_TEST
    if (!pending) return;
    pending = false; if (guard) esp_timer_stop(guard);
    Serial.printf("PDA UPDATE CONFIRMED=%s\n", esp_err_to_name(esp_ota_mark_app_valid_cancel_rollback()));
#endif
}
bool updateExpired() { return pending && millis() >= giveUpMs; }
void updateRollback() { ESP.restart(); } // As in giveUp().
void updateReport() {
    const auto *running = esp_ota_get_running_partition(), *boot = esp_ota_get_boot_partition(), *bad = esp_ota_get_last_invalid_partition();
    esp_app_desc_t last = {}; if (bad) esp_ota_get_partition_description(bad, &last);
    Serial.printf("UPDATE VERSION=%s RUNNING=%s BOOT=%s PENDING=%d STATE=%d PERCENT=%d NEXT=%s ROLLED=%s ASSETS=%u\n", updater ? updater->version().c_str() : "",
        running ? running->label : "", boot ? boot->label : "", pending, updater ? int(updater->state()) : -1, updater ? updater->percent() : 0,
        updater ? updater->incoming().c_str() : "", last.version, unsigned(files.size()));
}
} }
