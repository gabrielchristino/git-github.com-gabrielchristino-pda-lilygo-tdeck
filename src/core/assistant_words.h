#pragma once
// Word helpers shared by the parts of the assistant.
#include "pda/assistant.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace pda { namespace words {
using Tokens = std::vector<Token>;
const char filler[] = "a o as os um uma uns umas de do da dos das no na nos nas em pra pro pras pros para por favor pfv pf ai ae me mim eu ja agora entao e que q com se ta esta tao "
    "la aqui so voce vc pode poderia consegue quero queria gostaria saber ver dizer diz diga fala falar mostra mostrar lista listar preciso meu minha meus minhas isso esse essa este tem tenho ter "
    "tava sera sabe sabes ne oi ola hein mesmo ainda";
inline bool known(const Token &t, const char *words) { return t.used || listed(t.text, filler) || listed(t.text, words); }
inline bool fits(const Tokens &t, const char *words) { return std::all_of(t.begin(), t.end(), [&](const Token &x) { return known(x, words); }); }
inline bool has(const Tokens &t, const char *words) { return std::any_of(t.begin(), t.end(), [&](const Token &x) { return listed(x.text, words); }); }
inline std::string text(const Tokens &t) { std::string s; for (const auto &x : t) s += (s.empty() ? "" : " ") + x.text; return s; }
inline bool contains(const Tokens &t, const char *phrase) { return (" " + text(t) + " ").find(std::string(" ") + phrase + " ") != std::string::npos; }
inline size_t find(const Tokens &t, const char *words, size_t from = 0) { for (size_t i = from; i < t.size(); ++i) if (listed(t[i].text, words)) return i; return t.size(); }
inline void use(Tokens &t, const char *words) { for (auto &x : t) if (listed(x.text, words)) x.used = true; }
// Marks filler; what is left are the words that mean something.
inline std::string leftover(const std::string &raw, Tokens t, const char *words) {
    use(t, filler); use(t, words); std::string s = unusedText(raw, t, 0, t.size());
    while (!s.empty() && strchr("?.!,;:", s.back())) s.pop_back();
    return trimText(s);
}
inline std::string tidy(std::string s) {
    while (!s.empty() && strchr("?.!,;:| ", s.back())) s.pop_back();
    return trimText(s);
}
// Every word of the query appears in the text.
inline bool mentions(const std::string &folded, const std::string &query) {
    const auto words = tokenize(query); if (words.empty()) return false;
    return std::all_of(words.begin(), words.end(), [&](const Token &w) { return folded.find(w.text) != std::string::npos; });
}
inline CivilTime localNow(const System &sys) { return fromUtc(sys.utc(), sys.state.preferences.timezoneMinutes); }
const char clockNeeded[] = "Ajuste a data e a hora em Relógio para eu calcular isso.";
const char confirmHint[] = "\nDigite sim ou cancelar.";
const char destructive[] = "apaga apague apagar exclui exclua excluir deleta delete deletar remove remova remover";
inline bool compound(const Tokens &t) { for (size_t i = 1; i < t.size(); ++i) if (t[i - 1].text == "e" && listed(t[i].text, destructive)) return true; return false; }
inline std::string timeText(int hour, int minute) { char b[8]; snprintf(b, sizeof(b), "%02u:%02u", unsigned(hour) % 24, unsigned(minute) % 60); return b; }
} }
