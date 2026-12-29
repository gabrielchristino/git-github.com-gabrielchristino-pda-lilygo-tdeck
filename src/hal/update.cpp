#include "update.h"
#include "pda/map_update.h"
#include <Arduino.h>
#include <Preferences.h>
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
class Area : public FlashArea {
public:
    const esp_partition_t *partition = nullptr;
    size_t size() const override { return partition ? partition->size : 0; }
    bool read(size_t at, uint8_t *data, size_t n) override { return partition && esp_partition_read(partition, at, data, n) == ESP_OK; }
    bool write(size_t at, const uint8_t *data, size_t n) override { return partition && esp_partition_write(partition, at, data, n) == ESP_OK; }
    bool erase(size_t at, size_t n) override { return partition && esp_partition_erase_range(partition, at, n) == ESP_OK; }
};
Area assetsArea, spareArea;
// The map that waits for the restart: "size", "id" and how many starts tried to install it.
void forgetMap() {
    ::Preferences saved; if (!saved.begin("map-update", false)) return;
    if (saved.isKey("size")) saved.clear();
    saved.end();
}
class Slot : public UpdateTarget {
public:
    size_t capacity() override { const auto *next = esp_ota_get_next_update_partition(nullptr); return next ? next->size : 0; }
    bool begin(size_t) override {
        forgetMap(); // It waits in the same place.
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
class MapSlot : public MapUpdate {
public:
    MapSlot() : MapUpdate(assetsArea, spareArea) {}
    // The other copy of the system is still the way back while this one is on trial.
    bool begin(size_t size) override;
    bool finish() override {
        if (!MapUpdate::finish()) return false;
        ::Preferences saved; if (!saved.begin("map-update", false)) return false;
        // The size makes it valid: last.
        const bool ok = saved.putUInt("id", id()) && saved.putUInt("tries", 1) && saved.putUInt("size", size_) ; saved.end(); return ok;
    }
private:
    size_t size_ = 0;
};
MapSlot mapSlot;
Updater *updater = nullptr;
Assets files;
bool pending = false;
esp_timer_handle_t guard = nullptr;
bool MapSlot::begin(size_t size) { if (pending) return false; forgetMap(); size_ = size; return MapUpdate::begin(size); }
// A version still waiting for its confirmation at the next start is the bootloader's
// cue to go back: a plain reset is enough, whatever the rest of the system is doing.
// esp_ota_mark_app_invalid_rollback_and_reboot() left the device hung (28/12/2026).
void giveUp(void *) { software_reset(); }
}
void mapInstall(void (*progress)(int percent)) {
    assetsArea.partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, esp_partition_subtype_t(0x40), "assets");
    spareArea.partition = esp_ota_get_next_update_partition(nullptr);
    ::Preferences saved; if (!saved.begin("map-update", false)) return;
    const uint32_t size = saved.isKey("size") ? saved.getUInt("size") : 0, id = size ? saved.getUInt("id") : 0, tries = size ? saved.getUInt("tries") : 0;
    // A few starts, in case the power fails; then the phone sends it again.
    if (size && tries <= 5) saved.putUInt("tries", tries + 1);
    saved.end(); if (!size) return;
    const uint32_t started = millis(); const bool ok = tries <= 5 && mapSlot.install(size, id, progress);
    Serial.printf("PDA MAP INSTALLED=%d ID=%08x TRY=%u MS=%lu\n", ok, unsigned(id), unsigned(tries), (unsigned long)(millis() - started));
    forgetMap(); progress(100);
}
bool assetsBegin() {
    const auto *partition = assetsArea.partition;
    const void *data = nullptr; spi_flash_mmap_handle_t handle;
    if (!partition || esp_partition_mmap(partition, 0, partition->size, SPI_FLASH_MMAP_DATA, &data, &handle) != ESP_OK) return false;
    const bool ok = files.open(static_cast<const uint8_t *>(data), partition->size); mapSlot.setUsed(files.size());
    if (updater) updater->setMap(mapSlot, files.id());
    return ok;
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
    Serial.printf("UPDATE VERSION=%s RUNNING=%s BOOT=%s PENDING=%d STATE=%d PERCENT=%d NEXT=%s ROLLED=%s ASSETS=%u MAP=%08x\n", updater ? updater->version().c_str() : "",
        running ? running->label : "", boot ? boot->label : "", pending, updater ? int(updater->state()) : -1, updater ? updater->percent() : 0,
        updater ? updater->incoming().c_str() : "", last.version, unsigned(files.size()), unsigned(files.id()));
}
} }
