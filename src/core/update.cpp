#include "pda/update.h"
#include "pda/assets.h"
#include <cstring>

namespace pda {
namespace {
uint32_t u32(const uint8_t *p) { return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
std::string field(const uint8_t *p, size_t size) {
    std::string out; for (size_t i = 0; i < size && p[i] >= 32 && p[i] < 127; ++i) out += char(p[i]);
    return out;
}
json::Object line() { return json::Object().put("t", "ota"); }
}
ImageInfo describeImage(const uint8_t *data, size_t size) {
    // Image header (chip id at 12, ESP32-S3 = 9), first segment header, then esp_app_desc_t.
    constexpr size_t description = 32; ImageInfo out;
    if (size < description + 256 || data[0] != 0xE9 || data[12] != 9 || data[13] || u32(data + description) != 0xABCD5432u) return out;
    out.valid = true; out.version = field(data + description + 16, 32); out.project = field(data + description + 48, 32);
    out.assets = u32(data + description + 176); return out;
}
std::string Updater::fail(const char *code, const char *text) {
    if (state_ == State::Receiving && writer()) writer()->cancel();
    result(text); return line().put("err", code).str();
}
void Updater::result(const std::string &text) { state_ = State::Result; text_ = text; incoming_.clear(); size_ = done_ = 0; ++revision_; }
void Updater::clear() { if (state_ == State::Result) { state_ = State::Idle; text_.clear(); asked_ = false; ++revision_; } }
std::string Updater::ask(uint32_t now) {
    asked_ = true; ++revision_;
    if (state_ == State::Receiving || state_ == State::Ready) return "";
    state_ = State::Asking; since_ = now; text_.clear(); return line().put("check", 1).str();
}
void Updater::disconnected() {
    if (state_ == State::Asking) result("A conexão com o celular caiu.");
    else if (state_ == State::Receiving) fail("link", "A conexão caiu no meio. O celular tenta de novo mais tarde.");
}
std::string Updater::tick(uint32_t now) {
    if (state_ == State::Asking && uint32_t(now - since_) >= askTime) result("O celular não respondeu. Tente de novo.");
    if (state_ == State::Receiving && uint32_t(now - since_) >= silence) return fail("timeout", "O celular parou de enviar. Ele tenta de novo mais tarde.");
    return "";
}
std::string Updater::receive(const json::Value &m, uint32_t now) {
    if (!target_) return "";
    if (m.has("n")) {
        if (state_ == State::Receiving) writer()->cancel();
        const std::string kind = m.text("kind"); state_ = State::Idle; map_ = kind == "map";
        if (!kind.empty() && (!map_ || !mapTarget_)) { map_ = false; return fail("kind", "Este sistema não recebe isso pelo celular."); }
        const int64_t size = m.integer("n");
        if (size < 1024 || size > int64_t(writer()->capacity()))
            return fail("size", map_ ? "O mapa novo é grande demais para vir pelo celular: use o cabo." : "A versão nova não cabe no T-Deck.");
        if (!writer()->begin(size_t(size))) return fail("begin", "Não foi possível preparar a memória.");
        state_ = State::Receiving; size_ = size_t(size); done_ = 0; since_ = now; incoming_.clear(); text_.clear(); ++revision_;
        return line().put("ack", 0).str();
    }
    if (m.has("end")) {
        if (state_ != State::Receiving) return line().put("err", "idle").str();
        if (done_ != size_) return fail("incomplete", map_ ? "O mapa novo chegou incompleto." : "A versão nova chegou incompleta.");
        if (!writer()->finish()) { state_ = State::Idle; return fail("verify", map_ ? "O mapa novo não passou na verificação. Nada foi trocado." : "A versão nova não passou na verificação. Nada foi trocado."); }
        state_ = State::Ready; ++revision_; return line().put("ok", 1).str();
    }
    if (m.has("abort")) { if (state_ == State::Receiving) fail("abort", "O celular cancelou o envio."); return ""; }
    const std::string code = m.text("state");
    if (state_ != State::Asking || code.empty()) return "";
    if (code == "latest") result("O T-Deck já está na versão mais nova.");
    else if (code == "rolled") result("A última versão não funcionou neste T-Deck antes. Espere a próxima.");
    else if (code == "offline") result("O celular está sem internet.");
    else if (code == "cable") result("Esta versão traz um mapa novo: instale pelo cabo.");
    else if (code == "failed") result("Não foi possível baixar a versão nova.");
    else { since_ = now; ++revision_; } // checking, sending
    return "";
}
std::string Updater::block(const std::string &frame, uint32_t now) {
    if (state_ != State::Receiving) return ""; // What was still on the way after a failure.
    const auto *data = reinterpret_cast<const uint8_t *>(frame.data());
    if (frame.size() < 6 || frame.size() - 5 > maxBlock || data[0] != 1 || u32(data + 1) != done_ || frame.size() - 5 > size_ - done_)
        return fail("order", map_ ? "O mapa novo chegou com erro." : "A versão nova chegou com erro.");
    const size_t bytes = frame.size() - 5;
    if (!done_ && map_) {
        if (bytes < 24 || memcmp(data + 5, "PDAA", 4) || u32(data + 5 + 8) != size_) return fail("image", "O arquivo recebido não é um mapa do T-Deck.");
        if (u32(data + 5 + 4) != assetsFormat) return fail("format", "O mapa novo pede outra versão do sistema.");
        incoming_ = "Mapa novo";
    } else if (!done_) { // Nothing is written before the first block shows what it is.
        const auto image = describeImage(data + 5, bytes);
        if (!image.valid || image.project != "pda-os") return fail("image", "O arquivo recebido não é do T-Deck.");
        if (image.assets != assetsFormat) return fail("cable", "Esta versão traz um mapa novo: instale pelo cabo.");
        incoming_ = image.version;
    }
    if (!writer()->write(data + 5, bytes)) return fail("write", map_ ? "Não foi possível gravar o mapa novo." : "Não foi possível gravar a versão nova.");
    done_ += bytes; since_ = now; ++revision_;
    return line().put("ack", int64_t(done_)).str();
}
}
