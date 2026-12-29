// Everyday phrasing for the assistant. A request is accepted only when every
// word is accounted for: known words, a date, or text shown back for review.
#include "assistant_words.h"
#include <cstdlib>

namespace pda {
using namespace words;
namespace {
std::string span(int64_t seconds) {
    const auto minutes = (seconds + 59) / 60; if (minutes < 60) return std::to_string(minutes) + " min";
    return std::to_string(minutes / 60) + " h" + (minutes % 60 ? " " + std::to_string(minutes % 60) + " min" : "");
}
bool sameAlarm(const Alarm &a, const Alarm &b) { return a.id == b.id && a.label == b.label && a.hour == b.hour && a.minute == b.minute && a.days == b.days && a.enabled == b.enabled; }
}

// Services ---------------------------------------------------------------
std::string PdaServices::alarmText(const Alarm &a) const {
    return timeText(a.hour, a.minute) + " - " + alarmDays(a.days) + (a.label.empty() ? "" : " - " + a.label) + (a.enabled ? "" : " (desligado)");
}
std::string PdaServices::addAlarm(const Alarm &alarm) {
    if (alarm.hour > 23 || alarm.minute > 59 || alarm.days > 127 || alarm.label.size() > 48) return "Alarme inválido.";
    if (sys_.state.alarms.size() >= limits::alarms) return "Limite de alarmes atingido.";
    Alarm a = alarm; a.id = sys_.state.allocateId(); a.enabled = true; a.at = 0;
    if (!a.id) return "Limite de identificadores atingido.";
    sys_.state.alarms.push_back(a); return persist("Alarme criado: " + timeText(a.hour, a.minute) + (sys_.state.preferences.sound ? "." : ". O som do PDA está desligado: ligue para ele tocar."));
}
std::string PdaServices::editAlarm(const Alarm &expected, const Alarm &replacement) {
    auto *a = findById(sys_.state.alarms, expected.id);
    if (!a || !sameAlarm(*a, expected)) return "O alarme mudou ou foi excluído. Peça meus alarmes antes de alterar.";
    if (sys_.locked(expected.id)) return "Esse alarme é mantido pelo relógio. Altere por lá.";
    *a = replacement; a->id = expected.id; a->at = 0;
    return persist("Alarme alterado: " + alarmText(*a) + ".");
}
std::string PdaServices::deleteAlarm(const Alarm &expected) {
    auto *a = findById(sys_.state.alarms, expected.id);
    if (!a || !sameAlarm(*a, expected)) return "O alarme mudou ou foi excluído. Peça meus alarmes antes de excluir.";
    if (sys_.locked(expected.id)) return "Esse alarme é mantido pelo relógio. Altere por lá.";
    auto &items = sys_.state.alarms; items.erase(items.begin() + (a - items.data()));
    return persist("Alarme excluído.");
}
std::vector<uint32_t> PdaServices::eventsBetween(int64_t from, int64_t to, bool reminders) const {
    std::vector<const Appointment *> list; std::vector<uint32_t> ids;
    for (const auto &a : sys_.state.appointments) if (a.draft.empty() && a.start >= from && a.start < to && a.start && (!reminders || a.reminderMinutes >= 0)) list.push_back(&a);
    std::sort(list.begin(), list.end(), [](const Appointment *a, const Appointment *b) { return a->start < b->start; });
    for (const auto *a : list) ids.push_back(a->id);
    return ids;
}
std::vector<uint32_t> PdaServices::searchNotes(const std::string &words) const {
    std::vector<uint32_t> ids; for (const auto &n : sys_.state.notes) if (mentions(foldText(n.title + " " + n.text), words)) ids.push_back(n.id);
    return ids;
}

// Conversation -----------------------------------------------------------
std::string Assistant::respond(System &sys, const std::string &input) {
    previous_ = topic_; topic_ = Topic::None;
    auto reply = understand(sys, input);
    if (reply.empty()) topic_ = previous_; // Nothing happened: the conversation is where it was.
    if ((reply.empty() && !assistantTelemetryIntent(input)) || reply == refused) if (auto *log = host_ ? host_->requests() : nullptr) log->add(input);
    return reply;
}
std::string Assistant::understand(System &sys, const std::string &input) {
    const bool waiting = pending_ != Pending::None;
    auto reply = answer(sys, input);
    if (!reply.empty() || waiting || (host_ && assistantTelemetryIntent(input))) return reply;
    // Nothing understood: try once more with one-letter slips in command words fixed.
    static const char *commands[] = {"lembra", "lembrete", "avisa", "acorda", "agenda", "alarme", "alarmes", "bateria", "calculadora", "temporizador", "telefone", "contato", "contatos",
        "notas", "evento", "eventos", "compromisso", "musica", "volume", "mostra", "marca", "anota", "adiciona", "apaga", "celular", "amanha", "proxima", "pausa", "brilho", "tenho", "horas", "quanto", "minutos"};
    auto close = [](const std::string &a, const std::string &b) {
        if (a.size() < 5 || a == b || a.size() > b.size() + 1 || b.size() > a.size() + 1) return false;
        size_t i = 0; while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
        if (a.size() == b.size() && i + 1 < a.size() && a[i] == b[i + 1] && a[i + 1] == b[i] && a.substr(i + 2) == b.substr(i + 2)) return true;
        return a.substr(a.size() >= b.size() ? i + 1 : i) == b.substr(b.size() >= a.size() ? i + 1 : i);
    };
    const auto tokens = tokenize(input); std::string fixed; size_t copied = 0;
    for (size_t i = 0; i < tokens.size() && i < 5; ++i) {
        const auto &w = tokens[i].text; const char *found = nullptr;
        if (listed(w, filler) || w == "manha" || w == "conta") continue;
        for (const char *c : commands) { if (w == c) { found = nullptr; break; } if (!found && close(w, c)) found = c; }
        if (found) { fixed += input.substr(copied, tokens[i].begin - copied) + found; copied = tokens[i].end; }
    }
    if (!copied) return reply;
    fixed += input.substr(copied); reply = answer(sys, fixed);
    return reply.empty() ? reply : "Entendi: " + fixed + "\n" + reply;
}
std::string Assistant::talk(System &sys, const std::string &raw) {
    const auto t = tokenize(raw); if (t.empty()) return "";
    std::string r;
    if (!(r = smallTalk(sys, t)).empty()) return r;
    if (!(r = deviceTalk(sys, t)).empty()) return r;
    if (!(r = contactTalk(sys, raw, t)).empty()) return r;
    if (!(r = phoneTalk(sys, t, raw.find('?') != std::string::npos)).empty()) return r;
    if (!(r = noteTalk(sys, raw, t)).empty()) return r;
    if (!(r = alarmTalk(sys, raw)).empty()) return r;
    if (!(r = timerTalk(sys, t)).empty()) return r;
    if (!(r = dateTalk(sys, raw)).empty()) return r;
    if (!(r = agendaTalk(sys, raw)).empty()) return r;
    if (!(r = changeByName(sys, raw)).empty()) return r;
    if (!(r = createEvent(sys, raw)).empty()) return r;
    return openTalk(t);
}
std::string Assistant::smallTalk(System &sys, const Tokens &t) {
    if (has(t, "ajuda ajudar socorro") && fits(t, "ajuda ajudar socorro")) { cursor_ = Cursor::Help; offset_ = 0; return readPage(sys); }
    if (has(t, "valeu obrigado obrigada brigado brigada vlw obg") && fits(t, "valeu obrigado obrigada brigado brigada vlw obg muito tudo mano cara")) return "De nada!";
    if (has(t, "tchau falou flw") && fits(t, "tchau falou flw ate mais logo valeu")) return "Até mais!";
    if (!has(t, "oi ola opa eai oie hey bom boa") || !fits(t, "oi ola opa eai oie hey bom boa dia tarde noite tudo bem blz beleza")) return "";
    std::string hello = contains(t, "bom dia") ? "Bom dia!" : contains(t, "boa tarde") ? "Boa tarde!" : contains(t, "boa noite") ? "Boa noite!" : has(t, "bom boa") ? "" : "Oi!";
    if (hello.empty()) return "";
    if (sys.clockValid()) {
        if (contains(t, "bom dia")) return hello + "\n" + daySummary(sys, localNow(sys));
        PdaServices api(sys); const int zone = sys.state.preferences.timezoneMinutes; auto end = addDays(localNow(sys), 1); end.hour = end.minute = end.second = 0;
        const auto ids = api.eventsBetween(sys.utc(), toUtc(end, zone), false);
        if (!ids.empty()) { const auto *a = findById(sys.state.appointments, ids[0]); const auto when = fromUtc(a->start, zone); hello += " Hoje ainda tem " + a->title + " às " + timeText(when.hour, when.minute) + "."; }
    }
    return hello + " Como posso ajudar? Digite ajuda para ver exemplos.";
}
std::string Assistant::deviceTalk(System &sys, const Tokens &t) {
    if (has(t, "bateria carga bat") && fits(t, "bateria carga bat quanto quanta quantos qnt qto resta restam restante sobrou sobra porcentagem por cento nivel status como % tdeck t-deck pda aparelho celular telefone cel fone estado qual e")) {
        if (!host_) return "";
        if (has(t, "celular telefone cel fone")) {
            const auto *phone = host_->companion();
            if (!phone || !phone->online()) return "O celular não está conectado agora.";
            return phone->phoneBattery() < 0 ? "O celular ainda não informou a bateria." : "Bateria do celular: " + std::to_string(phone->phoneBattery()) + "%.";
        }
        const int percent = host_->battery();
        return percent < 0 ? "A leitura da bateria está indisponível agora." : "Bateria estimada: " + std::to_string(percent) + "%.";
    }
    if (host_ && has(t, "horas hora") && fits(t, "horas hora sao qual relogio certas certa")) {
        if (!sys.clockValid()) return "O relógio ainda não tem um horário válido. Ajuste a hora em Relógio.";
        const auto now = localNow(sys); return "Agora são " + timeText(now.hour, now.minute) + ".";
    }
    auto &p = sys.state.preferences;
    if (has(t, "brilho") || (has(t, "tela") && has(t, "clara escura"))) {
        const bool up = has(t, "aumenta aumentar aumente sobe mais maximo clara liga"), down = has(t, "diminui diminuir diminua abaixa abaixar baixa menos minimo escura reduz reduzir");
        if (!fits(t, "brilho tela clara escura aumenta aumentar aumente sobe mais maximo diminui diminuir diminua abaixa abaixar baixa menos minimo reduz reduzir deixa coloca poe bota pouco") || up == down) return "";
        int value = p.brightness + (up ? 4 : -4); if (has(t, "maximo")) value = 16; if (has(t, "minimo")) value = 1;
        p.brightness = uint8_t(std::max(1, std::min(16, value))); sys.configure(); sys.changed(true);
        return "Brilho em " + std::to_string(p.brightness) + " de 16.";
    }
    if (has(t, "som sons silencioso mudo") && !has(t, "musica celular") && fits(t, "som sons silencioso mudo modo liga ligar ligue ativa ativar desliga desligar desligue desativa desativar tira tirar deixa coloca poe bota pda tdeck")) {
        const bool off = has(t, "desliga desligar desligue desativa desativar tira tirar"), quiet = has(t, "silencioso mudo"), on = has(t, "liga ligar ligue ativa ativar");
        if (!off && !on && !quiet) return "";
        p.sound = quiet ? off : !off; sys.configure(); sys.changed(true);
        return p.sound ? "Som do PDA ligado." : "Som do PDA desligado. Alarmes, timer e lembretes só aparecem na tela.";
    }
    return "";
}
std::string Assistant::phoneTalk(System &sys, const Tokens &t, bool question) {
    auto *phone = host_ ? host_->companion() : nullptr; if (!phone) return "";
    const char offline[] = "O celular não está conectado agora. Abra o app Celular para ver a conexão.";
    const char musicWords[] = "musica musicas faixa som volume play pause pausa pausar toca tocar toque tocando continua continuar proxima proximo pula pular passa passar anterior volta voltar aumenta aumentar "
        "aumente sobe abaixa abaixar abaixe diminui diminuir baixa mais menos alto baixo solta da qual nome parar despausa celular quem canta cantando cantor banda artista som retoma";
    if ((has(t, "musica musicas faixa volume play pause pausa tocando") || (has(t, "som") && has(t, "aumenta aumentar aumente sobe abaixa abaixar abaixe diminui diminuir baixa"))) && fits(t, musicWords)) {
        if (!phone->online()) return offline;
        const auto &music = phone->music(); const std::string name = music.track.empty() ? "" : music.track + (music.artist.empty() ? "" : " - " + music.artist);
        const char *command = nullptr, *reply = nullptr;
        if (has(t, "aumenta aumentar aumente sobe") || contains(t, "mais alto")) { command = "volumeup"; reply = "Volume do celular aumentado."; }
        else if (has(t, "abaixa abaixar abaixe diminui diminuir baixa") || contains(t, "mais baixo")) { command = "volumedown"; reply = "Volume do celular reduzido."; }
        else if (!question && has(t, "proxima proximo pula pular passa passar")) { command = "next"; reply = "Próxima música no celular."; }
        else if (!question && has(t, "anterior volta voltar")) { command = "previous"; reply = "Música anterior no celular."; }
        else if (!question && (has(t, "pausa pausar pause parar") || t[0].text == "para")) { command = "pause"; reply = "Música em pausa."; }
        else if (has(t, "qual quem nome canta cantando cantor banda artista tocando") || question || t[0].text == "que") return name.empty() ? "O celular não informou nenhuma música." : (music.playing ? "Tocando: " : "Em pausa: ") + name;
        else if (has(t, "play toca tocar toque continua continuar solta despausa retoma")) { command = "play"; reply = "Pedi para o celular tocar."; }
        if (!command) return "";
        phone->musicCommand(command); return reply;
    }
    if (has(t, "tempo clima temperatura chover chuva chove chovendo previsao frio calor graus") && !has(t, "quanto falta") &&
        fits(t, "tempo clima temperatura chover chuva chove chovendo previsao frio calor graus vai fazer fazendo faz fora hoje amanha como qual quantos muito sol sair guarda-chuva levar celular")) {
        // The forecast answers for any of its days, with or without the phone.
        const auto &f = phone->forecast(); const int zone = sys.state.preferences.timezoneMinutes; Forecast::Now now;
        const auto *day = f.valid && sys.clockValid() ? f.day(dateKey(addDays(fromUtc(sys.utc(), zone), has(t, "amanha") ? 1 : 0)), zone) : nullptr;
        if (day) {
            const bool tomorrow = has(t, "amanha"); const int rain = tomorrow ? day->rain : f.rainAhead(sys.utc(), zone); std::string out;
            if (!tomorrow && f.now(sys.utc(), now)) out = "Agora: " + std::to_string(now.temp) + "°, " + lowerAscii(weatherText(now.code)) + ".\n";
            out += std::string(tomorrow ? "Amanhã: " : "Hoje: ") + "de " + std::to_string(day->low) + "° a " + std::to_string(day->high) + "°";
            if (tomorrow) out += std::string(", ") + lowerAscii(weatherText(day->code));
            out += ".\nChance de chuva: " + std::to_string(rain) + "%.";
            return out + (tomorrow || phone->online() ? "" : "\nDado da última conexão.");
        }
        const auto &w = phone->weather(); if (!w.valid) return phone->online() ? "O celular ainda não enviou a previsão." : offline;
        std::string out = "Agora: " + std::to_string(w.temp) + "°" + (w.text.empty() ? "" : ", " + w.text) + ".\nHoje: de " + std::to_string(w.low) + "° a " + std::to_string(w.high) + "°.";
        if (has(t, "amanha")) out += "\nO celular só me envia o tempo de hoje.";
        else if (has(t, "chover chuva chove guarda-chuva")) out += "\nNão recebo a chance de chuva, só a condição atual.";
        return out + (phone->online() ? "" : "\nDado da última conexão.");
    }
    if (has(t, "celular telefone cel fone") && has(t, "cade acha achar ache encontra encontrar procura procurar localiza localizar toca tocar toque onde apita apitar perdi chama chamar") &&
        fits(t, "celular telefone cel fone cade acha achar ache encontra encontrar procura procurar localiza localizar toca tocar toque onde apita apitar perdi chama chamar faz fazer foi parar tocando")) {
        if (!phone->online()) return offline;
        const bool stop = contains(t, "para de") || t[0].text == "para" || contains(t, "parar de"); phone->findPhone(!stop);
        return stop ? "Parei de tocar o celular." : "O celular está tocando por 30 segundos. Para parar: para de tocar o celular.";
    }
    if (has(t, "sincroniza sincronizar sincronize sincronizacao") && fits(t, "sincroniza sincronizar sincronize sincronizacao celular relogio tudo dados telefone faz")) {
        if (!phone->online()) return offline;
        phone->syncNow(); return "Comparando os dados com o celular.";
    }
    if (has(t, "mensagem mensagens aviso avisos notificacao notificacoes whatsapp zap") && fits(t, "mensagem mensagens aviso avisos notificacao notificacoes whatsapp zap alguma algum nova novas novo novos chegou chegaram le ler leia "
        "ultima ultimas ultimo ultimos quem mandou mandaram recebi quais qual quantas quantos nao lida lidas celular")) {
        const auto notices = phone->notices(); // A copy: reading marks the originals.
        if (notices.empty()) return phone->online() ? "Nenhum aviso do celular." : offline;
        std::string out = phone->online() ? "Avisos do celular:" : "Avisos da última conexão:"; size_t shown = 0;
        for (const auto &n : notices) {
            if (shown == 4) break;
            std::string body = n.text; if (body.size() > 160) { size_t end = 157; while (end && (uint8_t(body[end]) & 0xc0) == 0x80) --end; body = body.substr(0, end) + "..."; }
            out += "\n" + n.title + (n.app == n.title ? "" : " (" + n.app + ")") + (body.empty() ? "" : ": " + body); phone->read(n.id); ++shown;
        }
        if (notices.size() > shown) out += "\nMais " + std::to_string(notices.size() - shown) + " no app Mensagens.";
        return out;
    }
    return "";
}
std::string Assistant::openTalk(const Tokens &t) {
    static const struct { const char *names; AppId id; } names[] = {
        {"agenda", AppId::Agenda}, {"calendario", AppId::Calendar}, {"nota notas anotacoes", AppId::Notes}, {"desenho desenhos desenhar", AppId::Draw}, {"relogio cronometro alarmes alarme despertador", AppId::Clock},
        {"contatos contato", AppId::Contacts}, {"calculadora", AppId::Calculator}, {"planilha planilhas", AppId::Sheet}, {"diagnostico", AppId::InputTest}, {"ajustes ajuste configuracoes configuracao", AppId::Settings},
        {"jogos jogo jogar", AppId::Games}, {"mapa mapas gps", AppId::Map}, {"bluetooth", AppId::Bluetooth}, {"celular telefone", AppId::Phone}, {"sms mensagens", AppId::Sms}, {"clima previsao", AppId::Weather}};
    if (!host_ || !(has(t, "abre abra abrir vai ir entra entrar inicia jogar desenhar ver mostra") || t.size() == 1)) return "";
    for (const auto &n : names) if (has(t, n.names)) {
        const std::string words = std::string("abre abra abrir vai ir entra entrar inicia app aplicativo programa tela ") + n.names;
        if (!fits(t, words.c_str())) continue;
        for (size_t i = 0; i < appCount; ++i) if (apps[i].id == n.id) return host_->open(n.id) ? std::string("Abrindo ") + apps[i].name + "." : "Não consegui abrir agora.";
    }
    return "";
}

// Notes ------------------------------------------------------------------
std::string Assistant::noteTalk(System &sys, const std::string &raw, Tokens t) {
    const auto noun = find(t, "nota notas lista anotacao anotacoes"); if (noun == t.size() || compound(t)) return "";
    PdaServices api(sys);
    if (listed(t[noun].text, "notas anotacoes") && fits(t, "notas anotacoes quais quantas todas")) return records(sys, "minhas notas", "minhas notas");
    if (contains(t, "que nota") || contains(t, "qual nota") || contains(t, "quais notas") || listed(t[0].text, "procura procurar procure busca buscar acha achar encontra pesquisa")) {
        const auto query = leftover(raw, t, "procura procurar procure busca buscar acha achar encontra pesquisa nota notas anotacao anotacoes qual quais escrevi escrito escrita anotei coloquei falei sobre fala");
        if (query.empty()) return "";
        const auto ids = api.searchNotes(query); if (ids.empty()) return "Nenhuma nota fala de \"" + query + "\".";
        contextId_ = 0; offset_ = 0; rememberPositions(sys, true, ids); cursor_ = Cursor::Notes; return readPage(sys);
    }
    // "o que tem na nota compras", "abre a nota ideias", "ver a lista de compras"
    size_t head = 0; while (head < noun && listed(t[head].text, "abre abra abrir le ler leia ver mostra que tem o a na minha eu tenho escrito esta ta me")) ++head;
    if (head != noun || !noun || noun + 1 >= t.size()) return "";
    const auto name = tidy(raw.substr(t[noun + 1].begin)); auto ids = api.findNotes(name); size_t at = noun + 1;
    if (ids.empty() && at + 1 < t.size() && listed(t[at].text, "de da do das dos")) ids = api.findNotes(tidy(raw.substr(t[at + 1].begin)));
    if (ids.empty()) return "Não achei a nota \"" + name + "\". Peça minhas notas para ver a lista.";
    const std::string command = ids.size() == 1 ? "le nota #" + std::to_string(ids[0]) : "le nota " + name; return records(sys, command, foldText(command));
}
std::string Assistant::appendTalk(System &sys, const std::string &raw) {
    auto t = tokenize(raw); if (t.size() < 4 || !listed(t[0].text, "adiciona acrescenta acrescente acrescentar poe ponha por bota bote botar coloca inclui anota escreve escreva soma")) return "";
    size_t noun = t.size();
    for (size_t i = 1; i < t.size(); ++i) if (listed(t[i].text, "nota lista") && (listed(t[i - 1].text, "na a nas") || (i > 1 && t[i - 1].text == "minha" && listed(t[i - 2].text, "na a")))) noun = i;
    if (noun >= t.size() - 1) return "";
    size_t left = noun - 1; if (t[left].text == "minha") --left;
    size_t name = noun + 1; if (name + 1 < t.size() && listed(t[name].text, "de da do das dos")) ++name;
    std::string item = left > 1 ? tidy(raw.substr(t[1].begin, t[left - 1].end - t[1].begin)) : ""; size_t end = t.size();
    if (item.empty()) for (size_t i = name; i < t.size(); ++i) if (t[i].colon && i + 1 < t.size()) { end = i + 1; item = trimText(raw.substr(t[i + 1].begin)); break; }
    if (item.empty()) return "";
    const auto title = tidy(raw.substr(t[name].begin, t[end - 1].end - t[name].begin)); PdaServices api(sys);
    const auto ids = api.findNotes(title);
    if (ids.empty()) {
        if (item.size() + title.size() > 1000) return "Texto da nota inválido.";
        pending_ = Pending::Note; first_ = item; second_ = title; return "Ainda não há a nota \"" + title + "\". Criar com:\n" + item + confirmHint;
    }
    if (ids.size() > 1) { rememberPositions(sys, true, ids); cursor_ = Cursor::Notes; offset_ = 0; return "Mais de uma nota combina. Repita com o título completo:\n" + readPage(sys); }
    return previewAppend(sys, ids[0], item);
}
std::string Assistant::previewAppend(System &sys, uint32_t id, const std::string &item) {
    const auto *note = findById(sys.state.notes, id); if (!note) return "A nota foi excluída. Peça minhas notas para ver a lista.";
    if (sys.locked(id)) return "Essa nota é mantida pelo celular ou pelo relógio. Altere por lá.";
    noteBefore_ = *note; first_ = noteBefore_.text + (noteBefore_.text.empty() || noteBefore_.text.back() == '\n' ? "" : "\n") + item;
    if (first_.size() > limits::noteBytes) return "A nota está cheia.";
    pending_ = Pending::EditNote; return "Acrescentar em " + noteBefore_.title + ":\n" + item + confirmHint;
}

// Contacts ---------------------------------------------------------------
std::string Assistant::contactTalk(System &sys, const std::string &raw, Tokens t) {
    static const char nouns[] = "telefone tel numero celular cel zap whatsapp whats contato contatos fone num";
    PdaServices api(sys); if (compound(t)) return "";
    // Trailing phone number, possibly split by spaces.
    size_t first = t.size(), digits = 0;
    while (first > 0) {
        const std::string piece = raw.substr(t[first - 1].begin, t[first - 1].end - t[first - 1].begin); size_t n = 0; bool ok = true;
        for (const char c : piece) { if (c >= '0' && c <= '9') ++n; else if (!strchr("+-()?.", c)) ok = false; }
        if (!ok || !n) break;
        digits += n; --first;
    }
    const bool number = digits >= 8 && digits <= 15;
    if (number) {
        const std::string phone = tidy(raw.substr(t[first].begin)); std::string bare; for (const char c : phone) if (c >= '0' && c <= '9') bare += c;
        Tokens head(t.begin(), t.begin() + first);
        if (has(head, "quem")) {
            if (!fits(head, "quem numero telefone celular")) return "";
            for (const auto &c : sys.state.contacts) {
                std::string own; for (const char x : c.phone) if (x >= '0' && x <= '9') own += x;
                const auto n = std::min(own.size(), bare.size());
                if (n >= 8 && !own.compare(own.size() - n, n, bare, bare.size() - n, n)) return c.name + ": " + c.phone;
            }
            return "Esse número não está nos contatos.";
        }
        if (!has(head, nouns) || !has(head, "salva salvar salve adiciona adicionar add cria criar novo cadastra cadastrar grava gravar guarda registra coloca poe bota contato")) return "";
        auto name = leftover(raw, head, (std::string(nouns) + " salva salvar salve adiciona adicionar add cria criar novo cadastra cadastrar grava gravar guarda registra coloca poe bota chamado chamada").c_str());
        // Keep the inner words of names such as "Zé da Oficina".
        const auto parts = tokenize(name); if (parts.empty()) return "";
        size_t a = 0, b = head.size(); while (a < b && head[a].text != parts.front().text) ++a; while (b > a + 1 && head[b - 1].text != parts.back().text) --b;
        name = tidy(raw.substr(head[a].begin, head[b - 1].end - head[a].begin)); if (name.empty() || name.size() > 128) return "";
        pending_ = Pending::Contact; first_ = name; second_ = phone; return "Criar contato:\n" + name + "\n" + phone + confirmHint;
    }
    for (size_t i = 0; i + 2 < t.size() + 1; ++i) {
        if (!listed(t[i].text, nouns) || i + 1 >= t.size() || !listed(t[i + 1].text, "de da do das dos")) continue;
        size_t name = i + 2; if (name >= t.size()) return "";
        if (listed(t[name].text, nouns)) continue; // "número do telefone da Tamires"
        for (size_t k = 0; k < i; ++k) if (!known(t[k], (std::string(nouns) + " qual quais passa passar manda e acha procura busca").c_str())) return "";
        topic_ = Topic::Contact; return api.contact(tidy(raw.substr(t[name].begin)));
    }
    return "";
}

// Alarms and timer -------------------------------------------------------
std::string Assistant::previewAlarm(System &sys) {
    PdaServices api(sys); std::string out = "Criar alarme: " + api.alarmText(alarmAfter_);
    if (sys.clockValid()) { const auto ring = fromUtc(nextRing(alarmAfter_, sys.utc(), sys.state.preferences.timezoneMinutes), sys.state.preferences.timezoneMinutes); out += "\nToca " + dayText(ring) + "."; }
    pending_ = Pending::NewAlarm; return out + confirmHint;
}
std::string Assistant::alarmTalk(System &sys, const std::string &raw) {
    auto t = tokenize(raw); if (compound(t)) return "";
    const bool noun = has(t, "alarme alarmes despertador despertadores"), wake = has(t, "acorda acorde acordar desperta desperte despertar") || contains(t, "me chama") || contains(t, "me chame");
    if (!noun && !wake) return "";
    PdaServices api(sys); auto &alarms = sys.state.alarms;
    const char off[] = "desliga desligar desligue desativa desativar desative cancela cancelar cancele silencia pausa", on[] = "liga ligar ligue ativa ativar ative reativa religa", erase[] = "apaga apagar apague exclui excluir exclua remove remover deleta deletar tira tirar",
        change[] = "muda mudar mude altera alterar altere troca trocar adia passa atrasa adianta";
    const char words[] = "alarme alarmes despertador despertadores acorda acorde acordar desperta desperte despertar chama chame cria crie coloca coloque poe ponha por bota bote marca define programa ajusta novo nova toca tocar toque faz horas hora horario depois "
        "quais qual quantos ligado ligados algum alguns todos proximo ativo ativos desliga desligar desligue desativa desativar desative cancela cancelar cancele silencia pausa liga ligar ligue ativa ativar ative reativa religa "
        "apaga apagar apague exclui excluir exclua remove remover deleta deletar tira tirar muda mudar mude altera alterar altere troca trocar passa";
    if (!sys.clockValid()) return clockNeeded;
    const auto now = localNow(sys); const bool edits = noun && has(t, change), selects = noun && (edits || has(t, off) || has(t, on) || has(t, erase));
    if (selects) {
        Tokens which = t, target; std::string whichRaw = raw;
        if (edits) {
            size_t cut = t.size(); for (size_t i = 1; i + 1 < t.size(); ++i) if (listed(t[i].text, "para pra pras pro")) cut = i;
            if (cut == t.size()) return "Diga o novo horário: muda o alarme das 6h30 para 7h.";
            which.assign(t.begin(), t.begin() + cut); target.assign(t.begin() + cut, t.end()); target[0].text = "as";
        }
        const auto when = parseWhen(which, now, When::Alarm); const auto label = leftover(whichRaw, which, words);
        std::vector<const Alarm *> found;
        for (const auto &a : alarms) {
            if (when.hasTime && !(a.minute == when.date.minute && (a.hour == when.date.hour || (!when.period && when.date.hour < 12 && a.hour == when.date.hour + 12)))) continue;
            if (when.days && !(a.days & when.days)) continue;
            if (!label.empty() && !mentions(foldText(a.label), label)) continue;
            found.push_back(&a);
        }
        if (alarms.empty()) return "Não há alarmes.";
        if (found.empty()) return "Não achei esse alarme. Peça meus alarmes para ver a lista.";
        if (found.size() > 1) { std::string out = "Qual deles? Diga o horário:"; for (const auto *a : found) out += "\n" + api.alarmText(*a); return out; }
        alarmBefore_ = alarmAfter_ = *found[0]; const auto shown = api.alarmText(alarmBefore_);
        if (has(t, erase)) { pending_ = Pending::DeleteAlarm; return "Apagar o alarme " + shown + "?" + confirmHint; }
        if (edits) {
            const auto next = parseWhen(target, now, When::Alarm);
            if (!next.hasTime && !next.days) return "Diga o novo horário: muda o alarme das 6h30 para 7h.";
            if (!fits(target, "alarme horas")) return "";
            if (next.hasTime) { alarmAfter_.hour = uint8_t(next.date.hour); alarmAfter_.minute = uint8_t(next.date.minute); }
            if (next.days) alarmAfter_.days = next.days;
            alarmAfter_.enabled = true; pending_ = Pending::EditAlarm; return "Mudar o alarme " + shown + "\npara " + api.alarmText(alarmAfter_) + "?" + confirmHint;
        }
        const bool enable = !has(t, off); if (alarmBefore_.enabled == enable) return std::string("Esse alarme já está ") + (enable ? "ligado: " : "desligado: ") + timeText(alarmBefore_.hour, alarmBefore_.minute) + ".";
        alarmAfter_.enabled = enable; pending_ = Pending::EditAlarm; return std::string(enable ? "Ligar" : "Desligar") + " o alarme " + shown + "?" + confirmHint;
    }
    const auto when = parseWhen(t, now, When::Alarm); const auto label = leftover(raw, t, words);
    if (!when.hasTime) {
        if (noun && label.empty() && !has(t, "cria crie coloca coloque poe ponha bota bote define programa novo")) {
            if (alarms.empty()) return "Não há alarmes. Para criar: me acorda às 6h30.";
            std::string out = "Alarmes:"; for (const auto &a : alarms) out += "\n" + api.alarmText(a);
            return out;
        }
        if (tokenize(label).size() > 4) return "";
        alarmAfter_ = Alarm(); alarmAfter_.days = when.repeat ? when.days : 0; alarmAfter_.label = label.size() <= 48 ? label : "";
        pending_ = Pending::AlarmTime; return "Para que horário? Responda, por exemplo, 6h30; cancelar descarta.";
    }
    if (tokenize(label).size() > 4 || label.size() > 48) return "";
    alarmAfter_ = Alarm(); alarmAfter_.hour = uint8_t(when.date.hour); alarmAfter_.minute = uint8_t(when.date.minute); alarmAfter_.days = when.repeat ? when.days : 0; alarmAfter_.label = label;
    if (when.hasDate) {
        const int zone = sys.state.preferences.timezoneMinutes; const auto ring = fromUtc(nextRing(alarmAfter_, sys.utc(), zone), zone);
        if (dateKey(ring) != dateKey(when.date)) { // A single alarm only knows its next time.
            date_ = toUtc(when.date, zone); if (date_ <= sys.utc()) return "Essa data já passou. Informe uma data futura.";
            first_ = label.empty() ? "Alarme" : label; reminder_ = true; pending_ = Pending::Event;
            return "Um alarme sem dias toca na próxima vez que der a hora. Para esse dia, crio um lembrete, que avisa uma vez.\n" + previewEvent(sys);
        }
    }
    for (const auto &a : alarms) if (a.enabled && a.hour == alarmAfter_.hour && a.minute == alarmAfter_.minute && a.days == alarmAfter_.days) return "Esse alarme já existe: " + api.alarmText(a) + ".";
    return previewAlarm(sys);
}
std::string Assistant::timerTalk(System &sys, Tokens t) {
    const bool noun = has(t, "timer temporizador"), counts = listed(t[0].text, "conta contar conte cronometra cronometrar cronometre") || (has(t, "marca marcar") && has(t, "relogio")),
        warns = has(t, "avisa avise avisar chama") && (contains(t, "quando passar") || contains(t, "quando passarem") || contains(t, "quando der") || contains(t, "daqui") || contains(t, "em"));
    if (!noun && !counts && !warns) return "";
    PdaServices api(sys);
    if (noun && has(t, "falta faltam resta restam quanto acabou") && fits(t, "timer temporizador falta faltam resta restam quanto quantos minutos tempo acabou acabar terminar")) return api.timer();
    uint64_t ms = 0;
    for (size_t n = std::min<size_t>(t.size(), 8); n > 0 && !ms; --n) for (size_t i = 0; i + n <= t.size() && !ms; ++i) {
        std::string joined; for (size_t k = i; k < i + n; ++k) joined += (k > i ? " " : "") + t[k].text;
        if (!parseDuration(joined, ms)) { ms = 0; continue; }
        for (size_t k = i; k < i + n; ++k) t[k].used = true;
    }
    for (const auto &x : t) if (x.text == "e" && !x.used) return "";
    if (!ms || !fits(t, "timer temporizador conta contar conte cronometra cronometrar cronometre marca marcar relogio bota bote poe coloca cria avisa avise avisar chama quando passar passarem der daqui dentro inicia liga faz contagem regressiva tempo ate")) return "";
    duration_ = ms; timerRevision_ = sys.timerRevision(); pending_ = Pending::Timer;
    const auto seconds = (ms + 999) / 1000;
    return std::string(sys.state.timerMs ? "Substituir o timer atual por " : "Iniciar timer de ") + std::to_string(seconds / 60) + " min " + std::to_string(seconds % 60) + " s?" + confirmHint;
}

// Dates and agenda -------------------------------------------------------
std::string Assistant::dateTalk(System &sys, const std::string &raw) {
    auto t = tokenize(raw); const int zone = sys.state.preferences.timezoneMinutes;
    const bool until = has(t, "falta faltam restam") && has(t, "quanto quantos quantas"), asks = has(t, "dia data") && has(t, "que qual quanto q") && !has(t, "tenho tem vou cai fazer");
    if (!until && !asks) return "";
    if (!sys.clockValid()) return clockNeeded;
    const auto now = localNow(sys); auto today = now; today.hour = today.minute = today.second = 0;
    const char words[] = "falta faltam restam quanto quantos quantas dia dias data tempo ate chegar qual semana semanas vai ser cai estamos seria";
    if (until) {
        const auto name = foldText(leftover(raw, t, words));
        CivilTime target = today; bool found = true; std::string event;
        if (name == "natal") { target.month = 12; target.day = 25; } else if (name == "ano novo" || name == "novo ano") { target.month = target.day = 1; } else if (name == "reveillon") { target.month = 12; target.day = 31; } else found = false;
        if (found) { if (dateKey(target) < dateKey(today)) ++target.year; }
        else {
            const auto when = parseWhen(t, now, When::Create); const auto rest = leftover(raw, t, words);
            if (when.hasDate && rest.empty()) { target = when.date; target.hour = target.minute = target.second = 0; }
            else {
                if (rest.empty()) return "";
                const Appointment *next = nullptr; for (const auto &a : sys.state.appointments) if (a.draft.empty() && a.start >= sys.utc() && mentions(foldText(a.title), rest) && (!next || a.start < next->start)) next = &a;
                if (!next) return "";
                const auto at = fromUtc(next->start, zone);
                if (next->start - sys.utc() < 86400) return "Faltam " + span(next->start - sys.utc()) + " para " + next->title + " (" + timeText(at.hour, at.minute) + ").";
                event = next->title; target = at; target.hour = target.minute = target.second = 0;
            }
        }
        const auto days = (toUtc(target, 0) - toUtc(today, 0)) / 86400;
        if (days < 0) return dayText(target) + " já passou.";
        return days ? (days == 1 ? "Falta 1 dia" : "Faltam " + std::to_string(days) + " dias") + " para " + (event.empty() ? dayText(target) : event + " (" + dayText(target) + ")") + "." : "É hoje!";
    }
    const auto when = parseWhen(t, now, When::Create); if (!fits(t, words) || when.hasTime) return "";
    const auto day = when.hasDate ? when.date : today; return (dateKey(day) == dateKey(today) ? "Hoje é " : "") + dayText(day) + ".";
}
std::string Assistant::listEvents(System &sys, const std::vector<uint32_t> &ids, const std::string &heading) {
    contextId_ = 0; offset_ = 0; rememberPositions(sys, false, ids); cursor_ = Cursor::Events;
    const auto page = readPage(sys); const auto line = page.find('\n');
    return heading + page.substr(line == std::string::npos ? page.size() : line);
}
std::string Assistant::agendaTalk(System &sys, const std::string &raw) {
    auto t = tokenize(raw); const bool question = raw.find('?') != std::string::npos;
    const char words[] = "agenda agendado agendada agendados compromisso compromissos evento eventos lembrete lembretes marcado marcada marcados livre ocupado ocupada algo alguma algum coisa coisas nada fazer faco vou programado "
        "programada proximo proxima proximos como quais qual quando temos to tou estou quem dia semana mes calendario horario tarefas tarefa";
    const bool subject = has(t, "agenda compromisso compromissos evento eventos lembrete lembretes livre ocupado ocupada marcado agendado fazer tarefas calendario"), have = has(t, "tenho tem temos vou"), how = has(t, "como");
    const bool asksWhen = has(t, "quando") || contains(t, "que horas") || contains(t, "que dia") || contains(t, "qual dia") || contains(t, "qual horario") || contains(t, "que hora");
    if (!subject && !have && !how && !asksWhen && !(t.size() && t[0].text == "agenda")) return "";
    if (!sys.clockValid()) return subject || have ? clockNeeded : "";
    const int zone = sys.state.preferences.timezoneMinutes; const auto now = localNow(sys); PdaServices api(sys);
    const auto when = parseWhen(t, now, When::Query); const auto rest = leftover(raw, t, words);
    const bool declares = has(t, "marca marque marcar cria crie agende agendar coloca poe bota adiciona novo remarca apaga cancela lembra lembre avisa manda liga"); if (declares) return "";
    if (rest.empty() && !asksWhen) {
        if (!when.any()) {
            if (has(t, "proximo proxima proximos")) { const auto ids = api.agendaItems(0, true, false); return ids.empty() ? "Nada marcado daqui para frente." : listEvents(sys, ids, "Próximo compromisso:"); }
            if (!has(t, "livre ocupado ocupada")) return "";
        }
        if (when.hasTime) { // "tenho algo às 15h?"
            if (!subject && !has(t, "algo alguma algum coisa")) return "";
        }
        CivilTime first = when.hasRange ? when.first : when.hasDate ? when.date : now, last = when.hasRange ? when.last : first;
        first.hour = first.minute = first.second = 0; last.hour = last.minute = last.second = 0;
        int64_t from = toUtc(first, zone), to = toUtc(addDays(last, 1), zone);
        std::string label = when.hasRange ? when.label : dateKey(first) == dateKey(now) ? "hoje, " + dayText(first) : dayText(first);
        if (!when.hasRange && when.period) { const int64_t noon = from + 12 * 3600, evening = from + 18 * 3600; if (when.period == 1) to = noon; else if (when.period == 2) { from = noon; to = evening; } else from = evening; label += when.period == 1 ? " de manhã" : when.period == 2 ? " à tarde" : " à noite"; }
        if (when.hasTime) { from = toUtc(when.date, zone) - 1800; to = from + 5400; label += " perto das " + timeText(when.date.hour, when.date.minute); }
        topic_ = Topic::Agenda; asked_ = raw;
        const auto ids = api.eventsBetween(from, to, has(t, "lembrete lembretes")); const bool free = has(t, "livre");
        if (ids.empty()) { contextId_ = 0; rememberPositions(sys, false, ids); cursor_ = Cursor::None; return (free ? "Sim. Nada marcado: " : "Nada marcado: ") + label + "."; }
        return listEvents(sys, ids, (free ? "Você tem compromisso: " : "Agenda: ") + label);
    }
    // "quando é o dentista?", "tenho dentista sexta?"
    if (!asksWhen && !(have && question && !when.hasTime)) return "";
    auto query = leftover(raw, t, "quando horas hora dia horario qual vai ser foi comeca comecar acontece marcado marcada tenho tem temos evento compromisso agenda sera cai fica quais proximo proxima");
    if (query.empty()) return "";
    std::vector<uint32_t> ids; bool future = false;
    for (const auto id : api.eventsBetween(1, INT64_MAX, false)) {
        const auto *a = findById(sys.state.appointments, id); if (!mentions(foldText(a->title), query)) continue;
        if (when.hasDate && dateKey(fromUtc(a->start, zone)) != dateKey(when.date)) continue;
        if (a->start >= sys.utc() && !future) { future = true; ids.clear(); }
        ids.push_back(id);
    }
    if (ids.empty()) return "Não encontrei \"" + query + "\" na agenda.";
    return listEvents(sys, ids, future ? "Na agenda:" : "Já passou:");
}
// "remarca dentista pra segunda às 10h", "cancela a academia de amanhã".
std::string Assistant::changeByName(System &sys, const std::string &raw) {
    auto t = tokenize(raw); if (t.size() < 2 || compound(t) || !sys.clockValid()) return "";
    const bool move = listed(t[0].text, "remarca remarcar reagenda muda mudar altera alterar adia adiar passa troca"), erase = listed(t[0].text, destructive) || listed(t[0].text, "cancela cancelar cancele desmarca desmarcar desmarque");
    if (!move && !erase) return "";
    size_t cut = t.size(); if (move) for (size_t i = 1; i + 1 < t.size(); ++i) if (listed(t[i].text, "para pra pras pro")) cut = i;
    if (move && cut == t.size()) return "";
    Tokens which(t.begin() + 1, t.begin() + cut); const int zone = sys.state.preferences.timezoneMinutes; const auto when = parseWhen(which, localNow(sys), When::Query);
    const auto name = leftover(raw, which, "evento compromisso lembrete nota data horario"); if (name.empty()) return "";
    PdaServices api(sys); std::vector<uint32_t> events; bool future = false;
    for (const auto id : api.eventsBetween(1, INT64_MAX, false)) {
        const auto *a = findById(sys.state.appointments, id); if (!mentions(foldText(a->title), name)) continue;
        if (when.hasDate && dateKey(fromUtc(a->start, zone)) != dateKey(when.date)) continue;
        if (a->start >= sys.utc() && !future) { future = true; events.clear(); }
        events.push_back(id);
    }
    std::vector<uint32_t> notes; if (erase && !when.any() && !listed(t[0].text, "cancela cancelar cancele desmarca desmarcar desmarque")) for (const auto &n : sys.state.notes) if (mentions(foldText(n.title), name)) notes.push_back(n.id);
    if (events.size() + notes.size() == 0) return "";
    if (events.size() + notes.size() > 1) return events.empty() ? "Mais de uma nota combina. Peça minhas notas e use a posição." : listEvents(sys, events, "Mais de um item combina. Repita com a posição:");
    const std::string command = notes.empty() ? (move ? "remarca evento #" : "apaga evento #") + std::to_string(events[0]) + (move ? " para " + raw.substr(t[cut + 1].begin) : "") : "apaga nota #" + std::to_string(notes[0]);
    return records(sys, command, foldText(command));
}
std::string Assistant::previewEvent(System &sys) {
    const auto when = fromUtc(date_, sys.state.preferences.timezoneMinutes); pending_ = Pending::Event;
    return std::string(reminder_ ? "Criar lembrete: " : "Criar evento: ") + first_ + "\n" + formatCivil(date_, sys.state.preferences.timezoneMinutes) + " (" + weekdayName(when) + ")" +
        (reminder_ ? "\nAviso no horário." : "\nSem aviso sonoro.") + "\nDigite sim, cancelar ou outro dia/horário.";
}
std::string Assistant::createEvent(System &sys, const std::string &raw) {
    auto t = tokenize(raw); if (!sys.clockValid() || t.empty() || compound(t)) return "";
    const auto now = localNow(sys); const auto when = parseWhen(t, now, When::Create); const int zone = sys.state.preferences.timezoneMinutes;
    std::vector<size_t> left; for (size_t i = 0; i < t.size(); ++i) if (!t[i].used) left.push_back(i);
    size_t i = 0; auto at = [&](size_t k) { return k < left.size() ? t[left[k]].text : std::string(); };
    while (listed(at(i), "me eu quero queria preciso por favor novo nova um uma ai oi")) ++i;
    enum { None, Event, Reminder, Weak, Declared } kind = None;
    if (listed(at(i), "lembra lembre lembrar avisa avise avisar relembra")) { kind = Reminder; ++i; if (at(i) == "eu") ++i; }
    else if (listed(at(i), "marca marque marcar agenda agende agendar")) { kind = Event; ++i; }
    else if (listed(at(i), "cria crie criar adiciona adicione coloca coloque poe ponha bota bote inclui registra faz define salva")) { kind = Weak; ++i; }
    else if (listed(at(i), "tenho temos vou")) { kind = Declared; ++i; }
    // Then "na minha agenda", "um evento", "um lembrete".
    const size_t mark = i; size_t k = i; while (listed(at(k), "um uma na no minha meu a o novo nova")) ++k;
    if (listed(at(k), "agenda calendario") && k > mark) { i = k + 1; if (kind != Reminder) kind = Event; k = i; while (listed(at(k), "um uma o a")) ++k; }
    if (listed(at(k), "evento compromisso lembrete")) { if (at(k) == "lembrete") kind = Reminder; else if (kind != Reminder) kind = Event; i = k + 1; }
    else if (kind == Event && listed(at(i), "um uma")) ++i;
    if (kind == None || kind == Weak || (kind == Declared && !(when.hasDate && when.hasTime))) return "";
    while (listed(at(i), "de que pra para pro sobre chamado chamada")) ++i;
    size_t end = left.size(); while (end > i && listed(at(end - 1), "de para pra no na em as e dia por favor pfv")) --end;
    if (i >= end) return "";
    // A date or time that could not be read must not end up in the title.
    for (size_t n = i; n < end; ++n) {
        const auto w = at(n); const auto mark = w.find_first_of("/:h"); const bool digit = w[0] >= '0' && w[0] <= '9';
        const bool stray = digit && mark != std::string::npos && w.find_first_not_of("0123456789/:h") == std::string::npos && (w[mark] != '/' || !when.hasDate);
        const bool month = n > i && at(n - 1) == "de" && listed(w, "janeiro fevereiro marco abril maio junho julho agosto setembro outubro novembro dezembro");
        if (stray || month || listed(w, "hoje amanha")) return "Não entendi bem a data ou o horário (" + w + "). Confira e repita, por exemplo: evento Dentista sexta às 15h.";
    }
    std::string title; for (size_t n = i; n < end; ++n) title += (title.empty() ? "" : " ") + raw.substr(t[left[n]].begin, t[left[n]].end - t[left[n]].begin);
    title = tidy(title); if (title.empty() || title.size() > 256) return "";
    if (kind == Declared && raw.find('?') != std::string::npos) return "";
    first_ = title; reminder_ = kind == Reminder; auto date = when.date;
    if (!when.hasDate && !when.hasTime) {
        pending_ = Pending::EventWhen; return std::string(reminder_ ? "Lembrete: " : "Evento: ") + title + "\nPara que dia e horário? Exemplo: amanhã 9h, ou daqui a 2 horas. Cancelar descarta.";
    }
    if (!when.hasDate) { // A time alone: its next occurrence.
        const int hour = date.hour, minute = date.minute; date = hour * 60 + minute > now.hour * 60 + now.minute ? now : addDays(now, 1); date.hour = hour; date.minute = minute; date.second = 0;
    }
    if (!when.hasTime) {
        date.hour = date.minute = date.second = 0; if (dateKey(date) < dateKey(now)) return "Essa data já passou. Informe uma data futura.";
        date_ = toUtc(date, 0); pending_ = Pending::EventTime;
        return std::string(reminder_ ? "Criar lembrete: " : "Criar evento: ") + title + "\n" + formatCivil(date_, 0, false) + " (" + weekdayName(date) + ")\nQual horário? Responda 9h, 15:30 ou às 9 da manhã; cancelar descarta.";
    }
    date_ = toUtc(date, zone); if (date_ <= sys.utc()) { resetDialogue(); return "Essa data já passou. Informe uma data futura."; }
    return previewEvent(sys);
}
// Answers a missing date or time, or corrects the one in the preview.
std::string Assistant::adjust(System &sys, const std::string &raw) {
    const bool asked = pending_ == Pending::EventWhen, alarm = pending_ == Pending::AlarmTime || pending_ == Pending::NewAlarm;
    if (!asked && !alarm && pending_ != Pending::Event) return "";
    if (!sys.clockValid()) { resetDialogue(); return clockNeeded; }
    const int zone = sys.state.preferences.timezoneMinutes; const auto now = localNow(sys);
    auto t = tokenize(raw); auto when = parseWhen(t, now, alarm ? When::Alarm : When::Create);
    if (!when.any()) { t = tokenize("as " + raw); when = parseWhen(t, now, alarm ? When::Alarm : When::Create); }
    const bool whole = fits(t, "muda mude troca melhor deixa coloca poe vez passa marca dia horas hora acho");
    if (alarm) {
        if (!whole || (!when.hasTime && !when.days)) return pending_ == Pending::AlarmTime ? "Para que horário? Responda, por exemplo, 6h30; cancelar descarta." : "";
        if (when.hasTime) { alarmAfter_.hour = uint8_t(when.date.hour); alarmAfter_.minute = uint8_t(when.date.minute); }
        else if (pending_ == Pending::AlarmTime) return "Para que horário? Responda, por exemplo, 6h30; cancelar descarta.";
        if (when.repeat) alarmAfter_.days = when.days;
        return previewAlarm(sys);
    }
    if (!whole || (!when.hasDate && !when.hasTime)) return asked ? "Para que dia e horário? Exemplo: amanhã 9h, ou daqui a 2 horas. Cancelar descarta." : "";
    auto date = asked ? now : fromUtc(date_, zone); date.second = 0;
    if (when.hasDate) { date.year = when.date.year; date.month = when.date.month; date.day = when.date.day; }
    if (when.hasTime) { date.hour = when.date.hour; date.minute = when.date.minute; }
    if (asked && !when.hasTime) {
        date.hour = date.minute = 0; if (dateKey(date) < dateKey(now)) return "Essa data já passou. Informe uma data futura.";
        date_ = toUtc(date, 0); pending_ = Pending::EventTime; return "Dia " + dayText(date) + ". Qual horário? Responda 9h ou 15:30; cancelar descarta.";
    }
    if (asked && !when.hasDate && toUtc(date, zone) <= sys.utc()) { const auto next = addDays(date, 1); date.year = next.year; date.month = next.month; date.day = next.day; }
    const auto utc = toUtc(date, zone); if (utc <= sys.utc()) return "Essa data já passou. Informe uma data futura, ou cancelar.";
    date_ = utc; return previewEvent(sys);
}
}
