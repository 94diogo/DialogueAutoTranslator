#include "PostEdit.h"

#include <map>
#include <set>
#include <vector>

namespace
{
    // Uma palavra da frase, com a pontuação de borda separada (ex.: "(Dá-me." -> lead "(", core "Dá-me", trail ".").
    struct Chunk
    {
        std::string lead;
        std::string core;
        std::string trail;
    };
    using Chunks = std::vector<Chunk>;

    bool IsLetterByte(unsigned char c)
    {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80;
    }

    bool IsCoreByte(unsigned char c)
    {
        return IsLetterByte(c) || (c >= '0' && c <= '9') || c == '-' || c == '\'';
    }

    bool IsLetters(const std::string& s)
    {
        if (s.empty()) {
            return false;
        }
        for (unsigned char c : s) {
            if (!IsLetterByte(c)) {
                return false;
            }
        }
        return true;
    }

    bool IsAsciiWord(const std::string& s)
    {
        if (s.empty()) {
            return false;
        }
        for (unsigned char c : s) {
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
                return false;
            }
        }
        return true;
    }

    bool EndsWith(const std::string& s, const std::string& suffix)
    {
        return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    // Minúsculas para ASCII e para letras latinas acentuadas (UTF-8, U+00C0..U+00DE).
    std::string Lower(const std::string& s)
    {
        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(s[i]);
            if (c >= 'A' && c <= 'Z') {
                out += static_cast<char>(c + 32);
            } else if (c == 0xC3 && i + 1 < s.size()) {
                unsigned char d = static_cast<unsigned char>(s[i + 1]);
                if (d >= 0x80 && d <= 0x9E && d != 0x97) {
                    d = static_cast<unsigned char>(d + 0x20);
                }
                out += static_cast<char>(c);
                out += static_cast<char>(d);
                ++i;
            } else {
                out += static_cast<char>(c);
            }
        }
        return out;
    }

    bool StartsUpper(const std::string& s)
    {
        if (s.empty()) {
            return false;
        }
        unsigned char c = static_cast<unsigned char>(s[0]);
        if (c >= 'A' && c <= 'Z') {
            return true;
        }
        if (c == 0xC3 && s.size() > 1) {
            unsigned char d = static_cast<unsigned char>(s[1]);
            return d >= 0x80 && d <= 0x9E && d != 0x97;
        }
        return false;
    }

    std::string CapFirst(const std::string& s)
    {
        if (s.empty()) {
            return s;
        }
        std::string out = s;
        unsigned char c = static_cast<unsigned char>(s[0]);
        if (c >= 'a' && c <= 'z') {
            out[0] = static_cast<char>(c - 32);
        } else if (c == 0xC3 && s.size() > 1) {
            unsigned char d = static_cast<unsigned char>(s[1]);
            if (d >= 0xA0 && d <= 0xBE && d != 0xB7) {
                out[1] = static_cast<char>(d - 0x20);
            }
        }
        return out;
    }

    Chunk MakeChunk(const std::string& word)
    {
        size_t a = 0;
        while (a < word.size() && !IsCoreByte(static_cast<unsigned char>(word[a]))) {
            ++a;
        }
        size_t b = word.size();
        while (b > a && !IsCoreByte(static_cast<unsigned char>(word[b - 1]))) {
            --b;
        }
        return Chunk{word.substr(0, a), word.substr(a, b - a), word.substr(b)};
    }

    Chunks Split(const std::string& s)
    {
        Chunks out;
        size_t i = 0;
        while (i < s.size()) {
            while (i < s.size() && s[i] == ' ') {
                ++i;
            }
            if (i >= s.size()) {
                break;
            }
            size_t j = i;
            while (j < s.size() && s[j] != ' ') {
                ++j;
            }
            out.push_back(MakeChunk(s.substr(i, j - i)));
            i = j;
        }
        return out;
    }

    std::string Join(const Chunks& c)
    {
        std::string out;
        for (size_t i = 0; i < c.size(); ++i) {
            if (i > 0) {
                out += ' ';
            }
            out += c[i].lead + c[i].core + c[i].trail;
        }
        return out;
    }

    // Início de frase: primeira palavra, ou depois de palavra que termina em . ! ? ,
    bool SentenceStart(const Chunks& c, size_t i)
    {
        if (i == 0) {
            return true;
        }
        const std::string& tr = c[i - 1].trail;
        if (tr.empty()) {
            return false;
        }
        char last = tr.back();
        return last == '.' || last == '!' || last == '?' || last == ',';
    }

    const std::map<std::string, std::string> kImperative = {
        {"Dá", "Dê"}, {"Diz", "Diga"}, {"Vem", "Venha"}, {"Fala", "Fale"}, {"Mantém", "Mantenha"},
        {"Pára", "Pare"}, {"Sai", "Saia"}, {"Vai", "Vá"}, {"Volta", "Volte"}, {"Deixa", "Deixe"},
        {"Fica", "Fique"}, {"Toma", "Pegue"}, {"Traz", "Traga"}, {"Peguem", "Pegue"}, {"Tomem", "Pegue"},
        {"Levem", "Leve"}, {"Faz", "Faça"}, {"Põe", "Ponha"}, {"Ouve", "Ouça"}, {"Vê", "Veja"}, {"Lê", "Leia"},
        {"Segue", "Siga"}, {"Espera", "Espere"}, {"Escuta", "Escute"}, {"Corre", "Corra"}, {"Anda", "Ande"},
        {"Mostra", "Mostre"}, {"Entra", "Entre"}, {"Senta", "Sente"}, {"Cala", "Cale"}, {"Tira", "Tire"},
    };

    const std::map<std::string, std::string> kPronounBR = {
        {"me", "me"}, {"te", "te"}, {"lhe", "lhe"}, {"nos", "nos"}, {"vos", "lhes"},
    };

    // Verbos em tu (pt-PT) -> você (pt-BR), palavra inteira.
    const std::map<std::string, std::string> kTuIndicativo = {
        {"dizes", "diz"}, {"encontraste", "encontrou"}, {"deves", "deve"}, {"fazes", "faz"}, {"tens", "tem"},
        {"vens", "vem"}, {"queres", "quer"}, {"sabes", "sabe"}, {"podes", "pode"}, {"vês", "vê"}, {"ouves", "ouve"},
        {"és", "é"}, {"estás", "está"}, {"dás", "dá"}, {"vais", "vai"}, {"devias", "devia"}, {"tinhas", "tinha"},
        {"sentes", "sente"}, {"pensas", "pensa"}, {"dizias", "dizia"}, {"fizeste", "fez"}, {"viste", "viu"},
        {"foste", "foi"}, {"voltaste", "voltou"}, {"chegaste", "chegou"}, {"falaste", "falou"},
        {"estiveste", "esteve"}, {"eras", "era"}, {"vieste", "veio"}, {"trouxeste", "trouxe"},
        {"disseste", "disse"}, {"ficaste", "ficou"}, {"saíste", "saiu"}, {"deixaste", "deixou"},
    };

    const std::map<std::string, std::string> kTeu = {
        {"teu", "seu"}, {"teus", "seus"}, {"tua", "sua"}, {"tuas", "suas"},
    };

    // Vocabulário pt-PT -> pt-BR (palavra inteira; "casa de banho" tratada à parte).
    const std::map<std::string, std::string> kVocab = {
        {"estala", "estalagem"}, {"rapariga", "garota"}, {"rapaz", "garoto"}, {"autocarro", "ônibus"},
        {"comboio", "trem"}, {"frigorífico", "geladeira"}, {"telemóvel", "celular"}, {"equipa", "equipe"},
        {"facto", "fato"}, {"ecrã", "tela"}, {"pequeno-almoço", "café da manhã"}, {"taberna", "taverna"},
        {"jaro", "jarl"}, {"pão-de-ló", "pão de ló"},
    };

    bool IsAux(const std::string& core, bool withExtra)
    {
        static const std::set<std::string> base = {"está", "estou", "estás", "estamos", "estão", "estava", "estavam"};
        static const std::set<std::string> extra = {"estive", "estiveste", "estávamos"};
        const std::string l = Lower(core);
        return base.count(l) > 0 || (withExtra && extra.count(l) > 0);
    }

    bool IsInfinitive(const std::string& w)
    {
        const std::string l = Lower(w);
        return IsLetters(l) && l.size() > 2 && (EndsWith(l, "ar") || EndsWith(l, "er") || EndsWith(l, "ir"));
    }

    std::string Gerund(const std::string& inf)
    {
        if (inf == "ir") {
            return "indo";
        }
        if (EndsWith(inf, "ar")) {
            return inf.substr(0, inf.size() - 2) + "ando";
        }
        if (EndsWith(inf, "er")) {
            return inf.substr(0, inf.size() - 2) + "endo";
        }
        return inf.substr(0, inf.size() - 2) + "indo";
    }

    // "está a ver-te" -> "está te vendo"; "está a ver" -> "está vendo"
    Chunks Periphrasis(const Chunks& c)
    {
        Chunks out;
        size_t i = 0;
        while (i < c.size()) {
            if (i + 2 < c.size() && IsAux(c[i].core, false) && Lower(c[i + 1].core) == "a") {
                const std::string w = Lower(c[i + 2].core);
                const size_t d = w.rfind('-');
                if (d != std::string::npos) {
                    const std::string pr = w.substr(d + 1);
                    const std::string inf = w.substr(0, d);
                    if ((pr == "me" || pr == "te" || pr == "lhe" || pr == "nos") && IsInfinitive(inf)) {
                        out.push_back(Chunk{c[i].lead, c[i].core, ""});
                        out.push_back(Chunk{"", pr, ""});
                        out.push_back(Chunk{"", Gerund(inf), c[i + 2].trail});
                        i += 3;
                        continue;
                    }
                }
            }
            if (i + 2 < c.size() && IsAux(c[i].core, true) && Lower(c[i + 1].core) == "a" &&
                IsInfinitive(c[i + 2].core)) {
                out.push_back(Chunk{c[i].lead, c[i].core, ""});
                out.push_back(Chunk{"", Gerund(Lower(c[i + 2].core)), c[i + 2].trail});
                i += 3;
                continue;
            }
            out.push_back(c[i]);
            ++i;
        }
        return out;
    }

    // "Dá-me" -> "Me dê", "Diz-me" -> "Me diga", "afasta-te" -> "te afasta" (duas palavras separadas)
    Chunks Enclitic(const Chunks& c)
    {
        Chunks out;
        for (const auto& ch : c) {
            const size_t d = ch.core.rfind('-');
            if (d == std::string::npos || d == 0 || d + 1 >= ch.core.size()) {
                out.push_back(ch);
                continue;
            }
            const std::string verb = ch.core.substr(0, d);
            const std::string pr = ch.core.substr(d + 1);
            if (!(pr == "me" || pr == "te" || pr == "lhe" || pr == "nos" || pr == "vos") || !IsLetters(verb)) {
                out.push_back(ch);
                continue;
            }
            std::string verbOut;
            auto it = kImperative.find(verb);
            if (it != kImperative.end()) {
                verbOut = Lower(it->second);
            } else {
                const std::string lv = Lower(verb);
                if (EndsWith(lv, "ar") || EndsWith(lv, "er") || EndsWith(lv, "ir") || EndsWith(lv, "o") ||
                    EndsWith(lv, "a") || EndsWith(lv, "e")) {
                    verbOut = lv;
                } else {
                    out.push_back(ch);
                    continue;
                }
            }
            std::string pronoun = kPronounBR.at(pr);
            if (StartsUpper(ch.core)) {
                pronoun = CapFirst(pronoun);
            }
            out.push_back(Chunk{ch.lead, pronoun, ""});
            out.push_back(Chunk{"", verbOut, ch.trail});
        }
        return out;
    }

    // "encontrar-te" -> "te encontrar"; "encontrar-lhe" -> "lhe encontrar"
    void InfinitivePronoun(Chunks& c)
    {
        struct Rule
        {
            const char* suffix;
            const char* pronoun;
            const char* ending;
        };
        static const Rule rules[] = {
            {"ar-te", "te", "ar"}, {"er-te", "te", "er"}, {"ir-te", "te", "ir"},
            {"ar-lhe", "lhe", "ar"}, {"er-lhe", "lhe", "er"},
        };
        for (auto& ch : c) {
            for (const auto& r : rules) {
                const std::string suf = r.suffix;
                if (ch.core.size() > suf.size() && EndsWith(ch.core, suf)) {
                    const std::string stem = ch.core.substr(0, ch.core.size() - suf.size());
                    if (IsAsciiWord(stem)) {
                        ch.core = std::string(r.pronoun) + " " + stem + r.ending;
                    }
                    break;
                }
            }
        }
    }

    // "e te afasta" -> "e se afaste"
    Chunks ReflexiveSubj(const Chunks& c)
    {
        Chunks out;
        size_t i = 0;
        while (i < c.size()) {
            if (i + 2 < c.size()) {
                const std::string w = Lower(c[i].core);
                const std::string third = c[i + 2].core;
                if ((w == "e" || w == "para" || w == "que") && Lower(c[i + 1].core) == "te" &&
                    third.size() > 1 && (third.back() == 'a' || third.back() == 'A')) {
                    const std::string stem = third.substr(0, third.size() - 1);
                    if (IsLetters(stem)) {
                        out.push_back(c[i]);
                        out.push_back(Chunk{"", "se", ""});
                        out.push_back(Chunk{"", stem + "e", c[i + 2].trail});
                        i += 3;
                        continue;
                    }
                }
            }
            out.push_back(c[i]);
            ++i;
        }
        return out;
    }

    // "juro-o" -> "juro isso"
    void OEnclitic(Chunks& c)
    {
        static const std::set<std::string> verbs = {"juro", "digo", "prometo", "sei", "faço", "vejo", "pego"};
        for (auto& ch : c) {
            const std::string lc = Lower(ch.core);
            if (!EndsWith(lc, "-o") || ch.core.size() <= 2) {
                continue;
            }
            const std::string v = ch.core.substr(0, ch.core.size() - 2);
            if (verbs.count(Lower(v)) > 0) {
                ch.core = v + " isso";
            }
        }
    }

    // "tenho de" -> "tenho que"
    void DeToQue(Chunks& c)
    {
        static const std::set<std::string> verbs = {"tenho", "tens", "temos", "tem", "têm"};
        for (size_t i = 0; i + 1 < c.size(); ++i) {
            if (verbs.count(c[i].core) > 0 && c[i + 1].core == "de") {
                c[i + 1].core = "que";
            }
        }
    }

    // "na quinta" -> "na fazenda"
    void QuintaFarm(Chunks& c)
    {
        static const std::set<std::string> preps = {"à", "a", "da", "na", "pela", "dessa", "desta", "nesta", "nessa"};
        for (size_t i = 0; i + 1 < c.size(); ++i) {
            if (c[i].lead.empty() && c[i].trail.empty() && preps.count(Lower(c[i].core)) > 0 &&
                c[i + 1].lead.empty() && Lower(c[i + 1].core) == "quinta") {
                c[i + 1].core = "fazenda";
            }
        }
    }

    // Vocabulário, "casa de banho" (três palavras) e correções de "Temos de", "vamos de", "Mantenha a sua".
    Chunks Vocabulary(const Chunks& c)
    {
        Chunks out;
        size_t i = 0;
        while (i < c.size()) {
            if (i + 2 < c.size() && c[i].core == "casa" && c[i + 1].core == "de" && c[i + 2].core == "banho") {
                out.push_back(Chunk{c[i].lead, "banheiro", c[i + 2].trail});
                i += 3;
                continue;
            }
            if (i + 1 < c.size() && c[i].core == "Temos" && c[i + 1].core == "de") {
                out.push_back(c[i]);
                out.push_back(Chunk{"", "que", c[i + 1].trail});
                i += 2;
                continue;
            }
            if (i + 1 < c.size() && c[i].core == "vamos" && c[i + 1].core == "de") {
                out.push_back(Chunk{c[i].lead, c[i].core, c[i + 1].trail});
                i += 2;
                continue;
            }
            if (i + 2 < c.size() && (c[i].core == "Mantenha" || c[i].core == "Mantém") && c[i + 1].core == "a" &&
                c[i + 2].core == "sua") {
                out.push_back(Chunk{c[i].lead, "Mantenha", ""});
                out.push_back(Chunk{"", "sua", c[i + 2].trail});
                i += 3;
                continue;
            }
            auto it = kVocab.find(c[i].core);
            if (it != kVocab.end()) {
                out.push_back(Chunk{c[i].lead, it->second, c[i].trail});
            } else {
                out.push_back(c[i]);
            }
            ++i;
        }
        return out;
    }
}

std::string PostEditPtBr(const std::string& text)
{
    Chunks c = Split(text);
    if (c.empty()) {
        return text;
    }

    // "Vai ...?" -> "Você vai ..."
    if (!c.back().trail.empty() && c.back().trail.back() == '?' && c.size() > 2 && c[0].core == "Vai") {
        const std::string n = Lower(c[1].core);
        const bool verbLike = IsInfinitive(n);
        const bool pronoun = n == "nos" || n == "me" || n == "te" || n == "lhe";
        if (verbLike || pronoun) {
            c[0].core = "Você vai";
        }
    }

    c = Periphrasis(c);
    c = Enclitic(c);
    InfinitivePronoun(c);

    for (auto& ch : c) {
        auto it = kTuIndicativo.find(ch.core);
        if (it != kTuIndicativo.end()) {
            ch.core = it->second;
        }
    }

    for (size_t i = 0; i < c.size(); ++i) {
        if (!SentenceStart(c, i)) {
            continue;
        }
        auto it = kImperative.find(c[i].core);
        if (it != kImperative.end()) {
            c[i].core = it->second;
        }
    }

    for (auto& ch : c) {
        auto it = kTeu.find(ch.core);
        if (it != kTeu.end()) {
            ch.core = it->second;
        }
    }

    if (!c.empty() && c[0].core == "Porque") {
        c[0].core = "Por que";
    }
    for (auto& ch : c) {
        if (ch.core == "porquê") {
            ch.core = "por quê";
        } else if (ch.core == "Porquê") {
            ch.core = "Por quê";
        }
    }

    c = Periphrasis(c);
    c = ReflexiveSubj(c);
    OEnclitic(c);
    DeToQue(c);
    QuintaFarm(c);
    c = Vocabulary(c);
    return Join(c);
}

namespace
{
    void ReplaceAll(std::string& s, const std::string& from, const std::string& to)
    {
        for (std::size_t p = 0; (p = s.find(from, p)) != std::string::npos; p += to.size()) {
            s.replace(p, from.size(), to);
        }
    }

    // Lead byte de caractere CJK (U+4E00..U+9FFF em UTF-8 começa com E4..E9).
    bool IsCjkLead(unsigned char c)
    {
        return c >= 0xE4 && c <= 0xE9;
    }

    bool HasCjk(const std::string& s)
    {
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (IsCjkLead(static_cast<unsigned char>(s[i]))) {
                return true;
            }
        }
        return false;
    }

    // Nomes próprios que o modelo erra: o nome do lugar sai como "Hemu" ou como uma forma chinesa
    // própria. Só troca as formas erradas conhecidas (Riverwood nas línguas testadas).
    std::string FixNames(std::string s, const std::string& t)
    {
        if (t == "zh") {
            ReplaceAll(s, "河林镇", "河木镇");
            ReplaceAll(s, "河林", "河木镇");
            ReplaceAll(s, "Hemu", "河木镇");
        } else if (t == "ko") {
            ReplaceAll(s, "Hemu", "리버우드");
        } else if (t == "ja") {
            ReplaceAll(s, "Hemu", "リバーウッド");
            ReplaceAll(s, "ヘム町", "リバーウッド");
        } else if (t == "ru") {
            ReplaceAll(s, "Hemu", "Ривервуд");
            ReplaceAll(s, "Хему", "Ривервуд");
        } else if (t == "es" || t == "it" || t == "en") {
            ReplaceAll(s, "Hemu", "Riverwood");
        }
        return s;
    }

    // Pontuação ASCII vira a chinesa, mas só em texto que tem caracteres chineses.
    std::string ZhPunctuation(const std::string& s)
    {
        if (!HasCjk(s)) {
            return s;
        }
        std::string out;
        out.reserve(s.size() * 2);
        for (std::size_t i = 0; i < s.size(); ++i) {
            const char c = s[i];
            if (c == ',') {
                out += "，";
            } else if (c == '?') {
                out += "？";
            } else if (c == '!') {
                out += "！";
            } else if (c == ':') {
                out += "：";
            } else if (c == ';') {
                out += "；";
            } else if (c == '.' && i >= 3 && IsCjkLead(static_cast<unsigned char>(s[i - 3]))) {
                out += "。";
            } else {
                out += c;
            }
        }
        return out;
    }
}

std::string PostEdit(const std::string& text, const char* targetLang)
{
    if (!targetLang) {
        return text;
    }
    const std::string t(targetLang);
    if (t == "pt" || t == "pt-BR" || t == "pt_BR" || t == "pt-br" || t == "PT-BR" || t == "PT") {
        return PostEditPtBr(text);
    }
    std::string out = FixNames(text, t);
    if (t == "zh") {
        out = ZhPunctuation(out);
    }
    return out;
}
