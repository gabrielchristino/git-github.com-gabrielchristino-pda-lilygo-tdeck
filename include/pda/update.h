#pragma once
#include "pda/json.h"
#include <stddef.h>
#include <stdint.h>
#include <string>

namespace pda {
// What tools/version.py writes in the firmware image (esp_app_desc_t).
struct ImageInfo {
    bool valid = false; // An ESP32-S3 application with a description.
    std::string version, project;
    uint32_t assets = 0; // The assetsFormat it reads.
};
ImageInfo describeImage(const uint8_t *data, size_t size);

// Where a new firmware is written, the copy that is not running, or a new map (MapUpdate).
class UpdateTarget {
public:
    virtual ~UpdateTarget() = default;
    virtual size_t capacity() = 0;
    virtual bool begin(size_t size) = 0;
    virtual bool write(const uint8_t *data, size_t size) = 0;
    virtual bool finish() = 0; // Checks all of it and leaves it for the next start.
    virtual void cancel() = 0;
};

// A firmware or a map arriving from the phone, inside the encrypted link (docs/OTA.md).
class Updater {
public:
    enum class State : uint8_t { Idle, Asking, Receiving, Ready, Result };
    static constexpr size_t maxBlock = 4096;
    static constexpr uint32_t silence = 30000, askTime = 60000;
    void begin(UpdateTarget &target, const std::string &version, const std::string &failed = "") { target_ = &target; version_ = version; failed_ = failed; }
    // The map in use (Assets::id(), 0 without one) and where another is received.
    void setMap(UpdateTarget &target, uint32_t id) { mapTarget_ = &target; mapId_ = id; }
    bool takesMap() const { return mapTarget_; }
    uint32_t mapId() const { return mapId_; }
    bool isMap() const { return map_; } // What is arriving or ready is a map.
    const std::string &failed() const { return failed_; }       // The version this device came back from.
    const std::string &version() const { return version_; }     // Running now.
    const std::string &incoming() const { return incoming_; }   // Arriving, or waiting for the restart.
    State state() const { return state_; }
    int percent() const { return size_ ? int(uint64_t(done_) * 100 / size_) : 0; }
    // Why it ended without a new version, for the screen.
    const std::string &text() const { return text_; }
    bool asked() const { return asked_; } // From this device: worth covering the screen.
    uint32_t revision() const { return revision_; }
    // The person asks the phone to look now. The line to send, or empty.
    std::string ask(uint32_t now);
    void clear(); // The result was read.
    // The phone's lines and blocks. Each returns the answer, or empty.
    std::string receive(const json::Value &message, uint32_t now);
    std::string block(const std::string &frame, uint32_t now); // 1, u32 offset, bytes.
    std::string tick(uint32_t now);
    void disconnected();
private:
    UpdateTarget *target_ = nullptr, *mapTarget_ = nullptr; uint32_t mapId_ = 0; bool map_ = false;
    State state_ = State::Idle; bool asked_ = false;
    std::string version_, failed_, incoming_, text_;
    size_t size_ = 0, done_ = 0; uint32_t since_ = 0, revision_ = 0;
    UpdateTarget *writer() const { return map_ ? mapTarget_ : target_; }
    std::string fail(const char *code, const char *text);
    void result(const std::string &text);
};
}
