// Messages through the phone, the day's summary, requests that continue the
// last one, and the list of what was not understood.
#include "assistant_words.h"
#include "pda/datetime.h"

namespace pda {
using namespace words;
const char refused[] = "Esse pedido tem uma restrição que não consigo aplicar com segurança. Nada foi alterado.";
constexpr size_t RequestLog::capacity;
constexpr size_t RequestLog::itemBytes;
namespace {
const char smsWords[] = "sms torpedo", zapWords[] = "whatsapp whats zap zapzap wpp", anyWords[] = "mensagem msg recado";
const char toWords[] = "pra para pro pras pros a ao aos o as com";
const char offline[] = "O celular não está conectado agora. Nada foi enviado.";
const char confirmSend[] = "\nDigite sim para enviar ou cancelar.";
// Every word of the query is a whole word of the name.
bool named(const std::string &name, const Tokens &query) {
    const auto own = tokenize(name); if (query.empty()) return false;
    return std::all_of(query.begin(), query.end(), [&](const Token &q) { return std::any_of(own.begin(), own.end(), [&](const Token &o) { return o.text == q.text; }); });
}
std::string after(const std::string &raw, size_t at) {
    auto s = trimText(raw.substr(at)); while (!s.empty() && strchr(":,", s[0])) s = trimText(s.substr(1));
    return s;
}
size_t digitsIn(const std::string &s) {
    size_t n = 0; for (const char c : s) { if (c >= '0' && c <= '9') ++n; else if (!strchr("+-(). ", c)) return 0; }
    return n;
}
int ordinal(const std::string &w) { // -1 for the last one.
    static const char *const names[] = {"primeiro primeira 1", "segundo segunda 2", "terceiro terceira 3", "quarto quarta 4", "quinto quinta 5", "sexto sexta 6", "setimo setima 7", "oitavo oitava 8", "nono nona 9", "decimo decima 10"};
    for (int i = 0; i < 10; ++i) if (listed(w, names[i])) return i + 1;
    return listed(w, "ultimo ultima") ? -1 : 0;
}
}

// Requests not understood -------------------------------------------------
void RequestLog::add(const std::string &text) {
    std::string s = trimText(text); for (char &c : s) if (uint8_t(c) < 32) c = ' ';
    if (s.empty() || s.size() > itemBytes) return;
    const auto same = foldText(s); items_.erase(std::remove_if(items_.begin(), items_.end(), [&](const std::string &x) { return foldText(x) == same; }), items_.end());
    items_.push_back(s); if (items_.size() > capacity) items_.erase(items_.begin());
    changed_ = true;
}
void RequestLog::clear() { items_.clear(); changed_ = true; }
void RequestLog::setMorning(bool on) { morning_ = on; changed_ = true; }
void RequestLog::setGreeted(int day) { greeted_ = day; changed_ = true; }
std::string RequestLog::encode() const {
    std::string s = "pda1 " + std::to_string(greeted_) + (morning_ ? " 1\n" : " 0\n"); for (const auto &x : items_) s += x + "\n";
    return s;
}
void RequestLog::decode(const std::string &text) {
    items_.clear(); morning_ = true; greeted_ = 0; ready_ = true;
    int day = 0, on = 1; if (sscanf(text.c_str(), "pda1 %d %d", &day, &on) != 2) return;
    greeted_ = day; morning_ = on != 0;
    for (size_t at = text.find('\n'); at != std::string::npos && at + 1 < text.size();) { const auto end = text.find('\n', at + 1); add(text.substr(at + 1, end == std::string::npos ? end : end - at - 1)); at = end; }
    changed_ = false;
}
std::string Assistant::missedTalk(const std::string &raw) {
    const auto t = tokenize(raw); auto *log = host_ ? host_->requests() : nullptr;
    if (!log || !has(t, "nao") || !has(t, "entendeu entendido entendidos entendida entendidas entende")) return "";
    const char wipe[] = "limpa limpar limpe esquece esqueca";
    if (!fits(t, (std::string("nao entendeu entendido entendidos entendida entendidas entende pedido pedidos frase frases coisa coisas quais qual foi foram todos tudo ") + wipe + " " + destructive).c_str())) return "";
    if (has(t, wipe) || has(t, destructive)) { log->clear(); return "Lista de pedidos não entendidos apagada."; }
    cursor_ = Cursor::Missed; offset_ = 0; return missedPage();
}
std::string Assistant::missedPage() {
    const auto *log = host_ ? host_->requests() : nullptr; cursor_ = Cursor::None;
    if (!log || offset_ >= log->items().size()) return "Nenhum pedido guardado.";
    const auto &items = log->items(); std::string out = offset_ ? "" : "Não entendi estes pedidos, do mais novo ao mais antigo:"; const size_t end = std::min(items.size(), offset_ + 10);
    for (; offset_ < end; ++offset_) out += (out.empty() ? "• " : "\n• ") + items[items.size() - 1 - offset_];
    if (offset_ < items.size()) { cursor_ = Cursor::Missed; return out + "\nDigite mais para continuar."; }
    return out + "\nFicam só neste aparelho. Para apagar: apaga os pedidos não entendidos.";
}

// Messages ----------------------------------------------------------------
std::string Assistant::messageTalk(System &sys, const std::string &raw) {
    auto *phone = host_ ? host_->companion() : nullptr; const auto t = tokenize(raw); if (!phone || t.empty()) return "";
    enum { Any, Sms, Zap } channel = Any; bool reply = false, tell = false; size_t i = 1;
    auto channelAt = [&](size_t k) {
        if (k >= t.size()) return false;
        if (listed(t[k].text, smsWords)) channel = Sms; else if (listed(t[k].text, zapWords)) channel = Zap; else return listed(t[k].text, anyWords);
        return true;
    };
    auto at = [&](size_t k) { return k < t.size() ? t[k].text : std::string(); };
    if (listed(t[0].text, "responde responda responder")) {
        reply = true; if (at(i) == "ai") ++i;
        size_t k = i; if (listed(at(k), "a o ao")) ++k; // "a mensagem da Tamires"
        if (channelAt(k)) i = listed(at(k + 1), "de da do") ? k + 2 : k + 1;
    } else if (listed(t[0].text, "manda mande mandar envia envie enviar escreve escreva escrever")) {
        if (listed(at(i), "um uma")) ++i;
        if (!channelAt(i)) return "";
        ++i;
    } else if (channelAt(0)) {
        if (channel != Sms && !listed(at(1), "pra para pro")) return "";
        if (channel == Sms && t.size() == 1) return "";
    } else if (listed(t[0].text, "avisa avise avisar fala fale falar diz diga dizer")) tell = true;
    else return "";
    const bool start = t[i - 1].colon; // "responde: sim"
    if (!start) for (int k = 0; k < 3 && i < t.size() && listed(at(i), k ? "a o minha meu" : toWords); ++k) { if (t[i].colon) break; ++i; }
    // The name ends at a colon or at a word that opens the text.
    size_t end = i, cut = start ? t[i - 1].end : std::string::npos;
    if (!start) for (; end < t.size(); ++end) {
        if (listed(at(end), "que dizendo falando avisando perguntando")) { size_t k = end; if (at(k) != "que" && at(k + 1) == "que") ++k; cut = t[k].end; break; }
        if (t[end].colon) { cut = t[end].end; ++end; break; }
    }
    std::string name, text = cut == std::string::npos ? "" : after(raw, cut), number;
    const PhoneNotice *notice = nullptr; std::vector<const Contact *> contacts; std::string several;
    auto look = [&](size_t last) {
        notice = nullptr; contacts.clear(); several.clear(); number.clear();
        name = last > i ? tidy(raw.substr(t[i].begin, t[last - 1].end - t[i].begin)) : "";
        const Tokens query(t.begin() + i, t.begin() + last); const size_t digits = digitsIn(name);
        if (digits >= 8 && digits <= 15) { number = name; return true; }
        if (channel != Sms) for (const auto &n : phone->notices()) {
            if (!n.reply || (channel == Zap && foldText(n.app).find("whatsapp") == std::string::npos) || (!query.empty() && !named(n.title, query))) continue;
            if (!notice) { notice = &n; if (query.empty()) break; }
            else if (n.title != notice->title || n.app != notice->app) several += "\n" + n.title + " (" + n.app + ")";
        }
        if (query.empty()) return notice != nullptr;
        for (const auto &c : sys.state.contacts) if (foldText(c.name) == foldText(name)) contacts.push_back(&c);
        if (contacts.empty()) for (const auto &c : sys.state.contacts) if (named(c.name, query)) contacts.push_back(&c);
        return notice || !contacts.empty();
    };
    if (i >= t.size() && !reply && !start) return tell ? "" : "Para quem? Exemplo: manda sms pra Tamires: já vou.";
    bool found = look(std::min(end, t.size()));
    if (!found && !tell && !start) { // "responde Tamires chego em 10 minutos"
        const std::string full = name;
        for (size_t last = std::min(t.size(), i + 5); last > i && !found; --last) if ((found = look(last))) text = last < t.size() ? after(raw, t[last - 1].end) : "";
        if (!found) name = full;
    }
    if (tell && (!found || cut == std::string::npos || name.empty())) return "";
    if (reply && name.empty() && !notice) return "Não há mensagem para responder aqui.";
    message_ = Message();
    if (reply || channel == Zap || (channel == Any && notice)) {
        if (!notice) {
            const std::string who = contacts.size() == 1 ? contacts[0]->name : name;
            return (channel == Zap && !reply ? "Pelo WhatsApp só consigo responder quem mandou mensagem, e não há aviso de " + who + " aqui." : "Não há mensagem de " + who + " para responder.") +
                " Por SMS: manda sms pra " + who + ": texto.";
        }
        if (!several.empty()) return "Mais de uma conversa combina. Diga o nome completo:\n" + notice->title + " (" + notice->app + ")" + several;
        message_.notice = notice->id; message_.name = notice->title; message_.to = notice->app;
    } else {
        message_.sms = true;
        if (!number.empty()) message_.name = message_.to = number;
        else {
            if (contacts.empty()) return "Não achei \"" + name + "\" nos contatos. Também aceito o número: manda sms pro 11 98888-7777: oi.";
            if (contacts.size() > 1) { std::string out = "Mais de um contato combina. Diga o nome completo:"; for (const auto *c : contacts) out += "\n" + c->name; return out; }
            message_.name = contacts[0]->name; message_.to = contacts[0]->phone;
            if (message_.to.empty()) return message_.name + " está sem telefone nos contatos.";
        }
    }
    if (!phone->online()) return offline;
    return previewMessage(text);
}
std::string Assistant::previewMessage(const std::string &text) {
    const std::string head = message_.sms ? "Enviar SMS para " + message_.name + (message_.to == message_.name ? "" : " (" + message_.to + ")") : "Responder a " + message_.name + " (" + message_.to + ")";
    if (trimText(text).empty()) { pending_ = Pending::MessageText; return head + "\nO que devo escrever? Cancelar descarta."; }
    first_ = text; pending_ = Pending::Message; return head + ":\n" + text + confirmSend;
}
std::string Assistant::sendMessage(const Message &m, const std::string &text) {
    auto *phone = host_ ? host_->companion() : nullptr; if (!phone || !phone->online()) return offline;
    if (m.sms) return phone->sendSms(m.name, m.to, text) ? "Passei o SMS ao celular. Aviso aqui quando ele sair." : "Não consegui passar o SMS ao celular. Nada foi enviado.";
    const auto *notice = phone->notice(m.notice);
    if (!notice || notice->title != m.name) return "Essa conversa saiu dos avisos do celular. Nada foi enviado.";
    return phone->reply(m.notice, text) ? "Resposta passada ao celular." : offline;
}

// Summary -----------------------------------------------------------------
std::string Assistant::daySummary(System &sys, const CivilTime &which) {
    if (!sys.clockValid()) return clockNeeded;
    PdaServices api(sys); const int zone = sys.state.preferences.timezoneMinutes; const auto now = localNow(sys);
    auto day = which; day.hour = day.minute = day.second = 0; const bool today = dateKey(day) == dateKey(now);
    const int64_t midnight = toUtc(day, zone), end = toUtc(addDays(day, 1), zone), from = today ? sys.utc() : midnight;
    const auto ids = api.eventsBetween(from, end, false); contextId_ = 0; rememberPositions(sys, false, ids); listed_ = true; listedNotes_ = false; cursor_ = Cursor::None;
    std::string out = (today ? "Hoje, " : "") + dayText(day) + ": " + (ids.empty() ? "nada marcado" : ids.size() == 1 ? "1 compromisso" : std::to_string(ids.size()) + " compromissos") + ".";
    for (size_t i = 0; i < ids.size() && i < 6; ++i) { const auto *a = findById(sys.state.appointments, ids[i]); const auto at = fromUtc(a->start, zone); out += "\n" + std::to_string(i + 1) + ". " + timeText(at.hour, at.minute) + " " + a->title; }
    if (out[0] >= 'a' && out[0] <= 'z') out[0] = char(out[0] - 32);
    if (ids.size() > 6) out += "\nMais " + std::to_string(ids.size() - 6) + " na Agenda.";
    const Alarm *alarm = nullptr; int64_t ring = 0;
    for (const auto &a : sys.state.alarms) {
        if (!a.enabled) continue;
        const int64_t at = nextRing(a, a.days ? from - 1 : sys.utc(), zone); if (!today && (at < midnight || at >= end)) continue;
        if (!alarm || at < ring) { alarm = &a; ring = at; }
    }
    if (alarm) {
        const auto at = fromUtc(ring, zone); const auto key = dateKey(at);
        out += std::string("\n") + (today ? "Próximo alarme: " : "Alarme: ") + (!today || key == dateKey(now) ? "" : key == dateKey(addDays(now, 1)) ? "amanhã, " : dayText(at) + ", ") + timeText(at.hour, at.minute) + (alarm->label.empty() ? "" : " (" + alarm->label + ")") + ".";
    }
    const auto *phone = host_ ? host_->companion() : nullptr; if (!today || !phone) return out;
    const auto &w = phone->weather(); if (w.valid) out += "\nTempo: " + std::to_string(w.temp) + "°" + (w.text.empty() ? "" : ", " + w.text) + ", de " + std::to_string(w.low) + "° a " + std::to_string(w.high) + "°.";
    size_t unread = 0; std::string from3; for (const auto &n : phone->notices()) if (n.unread && !n.local()) { if (unread < 3) from3 += (unread ? ", " : "") + n.title; ++unread; }
    if (unread) out += "\n" + std::to_string(unread) + (unread == 1 ? " aviso não lido: " : " avisos não lidos: ") + from3 + (unread > 3 ? "..." : ".");
    const int battery = host_->battery(); if (battery >= 0 && battery < 20) out += "\nBateria do T-Deck em " + std::to_string(battery) + "%.";
    return out;
}
std::string Assistant::summaryTalk(System &sys, const std::string &raw) {
    auto t = tokenize(raw); const bool noun = has(t, "resumo resume resuma resumir");
    if (!noun && !(has(t, "como") && has(t, "dia") && has(t, "meu"))) return "";
    const char on[] = "liga ligar ligue ativa ativar", off[] = "desliga desligar desligue desativa desativar";
    if (noun && (has(t, on) || has(t, off))) {
        auto *log = host_ ? host_->requests() : nullptr; if (!log || !fits(t, (std::string("resumo manha automatico dia cedo ") + on + " " + off).c_str())) return "";
        log->setMorning(!has(t, off)); return log->morning() ? "Resumo da manhã ligado: aparece no primeiro uso, das 5h às 12h." : "Resumo da manhã desligado. Para ver quando quiser: resumo do dia.";
    }
    if (!sys.clockValid()) return clockNeeded;
    const auto when = parseWhen(t, localNow(sys), When::Query);
    if (when.hasRange || when.hasTime || when.period || !fits(t, "resumo resume resuma resumir como faz fazer faca vai ser sera estara ficou fica dia geral")) return "";
    topic_ = Topic::Summary; return daySummary(sys, when.hasDate ? when.date : localNow(sys));
}

// Continuing --------------------------------------------------------------
// Only rewrites: what comes out is a complete request, with its own preview.
std::string Assistant::followUp(System &sys, const std::string &raw) {
    const auto t = tokenize(raw); if (t.empty() || t.size() > 14) return "";
    auto again = [&](const std::string &request) { previous_ = Topic::None; return answer(sys, request); };
    const bool joined = t[0].text == "e" && t.size() > 1; const std::string rest = joined ? raw.substr(t[1].begin) : raw;
    if (previous_ == Topic::Math) {
        const auto first = tokenize(rest)[0].text; const bool sign = strchr("+-*/", rest[0]) != nullptr;
        if ((sign || listed(first, "mais menos vezes dividido multiplicado")) && rest.find_first_of("0123456789") != std::string::npos) {
            const auto from = lastValue_.find_first_of("-0123456789"); auto value = from == std::string::npos ? "" : lastValue_.substr(from);
            while (!value.empty() && strchr(". ", value.back())) value.pop_back();
            if (value.empty() || value.find_first_not_of("-0123456789.,") != std::string::npos) return "";
            return again((value[0] == '-' ? "(" + value + ")" : value) + " " + rest);
        }
    }
    if (joined && (previous_ == Topic::Agenda || previous_ == Topic::Summary) && sys.clockValid()) {
        const auto now = localNow(sys); auto u = tokenize(rest); const auto when = parseWhen(u, now, When::Query);
        if (when.any() && fits(u, "dia")) {
            if (previous_ == Topic::Summary && when.hasDate && !when.hasRange && !when.hasTime && !when.period) return again("resumo " + rest);
            if (when.hasDate || when.hasRange) return again("o que tenho " + rest);
            auto asked = tokenize(asked_); const auto before = parseWhen(asked, now, When::Query); // "e de manhã?" of the same day
            const auto day = previous_ == Topic::Agenda && before.hasDate ? before.date : now; char date[24]; snprintf(date, sizeof(date), "%02u/%02u/%04u", unsigned(day.day) % 100, unsigned(day.month) % 100, unsigned(day.year) % 10000);
            return again(std::string("o que tenho dia ") + date + " " + rest);
        }
    }
    if (joined && previous_ == Topic::Contact) {
        size_t k = 1; if (listed(t[k].text, "o a") && k + 1 < t.size() && listed(t[k + 1].text, "de da do")) ++k;
        if (listed(t[k].text, "de da do a o") && k + 1 < t.size()) ++k;
        const Tokens name(t.begin() + k, t.end()); bool known = false; for (const auto &c : sys.state.contacts) known = known || named(c.name, name);
        if (known) return again("telefone de " + tidy(raw.substr(t[k].begin)));
    }
    const bool move = listed(t[0].text, "remarca remarcar reagenda muda mudar altera alterar adia adiar passa troca"), read = listed(t[0].text, "abre abra abrir le ler leia mostra ver"),
        erase = listed(t[0].text, destructive) || listed(t[0].text, "cancela cancelar cancele desmarca desmarcar desmarque");
    if (move || read || erase) {
        size_t cut = t.size(); if (move) for (size_t i = 1; i + 1 < t.size(); ++i) if (listed(t[i].text, "para pra pras pro")) { cut = i; break; }
        if (move && cut == t.size()) return "";
        size_t k = 1; if (k < cut && listed(t[k].text, "o a")) ++k;
        if (cut - k > 1 || (cut == k && !move)) return "";
        std::string item; bool note = false; const int position = cut > k ? ordinal(t[k].text) : 0;
        if (position) {
            if (!listed_) return "";
            note = listedNotes_; const auto &ids = (note ? notePositions_ : eventPositions_).ids; item = std::to_string(position < 0 ? ids.size() : size_t(position));
        } else {
            if (cut > k && !listed(t[k].text, "ele ela isso esse essa este esta")) return "";
            if (contextId_) { note = contextNote_; item = "#" + std::to_string(contextId_); }
            else if (listed_ && (listedNotes_ ? notePositions_ : eventPositions_).ids.size() == 1) { note = listedNotes_; item = "1"; }
            else return "";
        }
        if (move && note) return "";
        if (move) { auto target = tokenize("as " + raw.substr(t[cut + 1].begin)); if (!sys.clockValid() || !parseWhen(target, localNow(sys), When::Create).any()) return ""; }
        const std::string request = std::string(move ? "remarca" : read ? "le" : "apaga") + (note ? " nota " : " evento ") + item + (move ? " para " + raw.substr(t[cut + 1].begin) : "");
        return records(sys, request, foldText(request));
    }
    if (contextId_ && contextNote_ && t.size() > 2 && listed(t[0].text, "adiciona acrescenta acrescente acrescentar poe ponha bota bote coloca inclui anota escreve escreva")) {
        size_t end = t.size(); if (listed(t[end - 1].text, "nela nele")) --end; else if (end > 3 && listed(t[end - 1].text, "nota lista") && listed(t[end - 2].text, "nessa nesta")) end -= 2; else return "";
        const auto item = tidy(raw.substr(t[1].begin, t[end - 1].end - t[1].begin)); if (!item.empty()) return previewAppend(sys, contextId_, item);
    }
    return "";
}
}
