#include "LanguageGate.h"

#include <cctype>
#include <set>

namespace
{
    // Palavras de função do inglês. Sem "a", "me", "do": coincidem com o português.
    const std::set<std::string> kEnglish = {
        "the", "and", "is", "are", "you", "to", "of", "my", "your", "it", "that", "this",
        "with", "for", "not", "be", "we", "what", "will", "have", "i", "he", "she", "they",
        "was", "were", "don't", "can", "get", "out", "come", "here", "there", "on", "in",
        "your", "its", "but", "or", "if", "so", "at", "from", "by", "just", "about",
        "let", "let's", "us", "our", "their", "them", "his", "her", "all", "some", "any",
        "more", "than", "very", "one", "up", "down", "into", "how", "why", "who", "when",
        "where", "which", "am", "has", "had", "been", "do", "does", "did", "would", "should",
        "could", "might", "must", "an", "because", "then", "now", "okay", "ok", "go", "help"};

    // Palavras de função do português. Sem "me", "do", "a": coincidem com o inglês.
    const std::set<std::string> kPortuguese = {
        "de", "que", "o", "os", "um", "uma", "umas", "não", "nao", "você", "voce",
        "em", "para", "com", "por", "eu", "se", "mas", "é", "está", "estou", "isso", "esse",
        "essa", "eles", "elas", "nós", "seu", "sua", "meu", "minha", "ele", "ela",
        "também", "muito", "já", "ao", "dos", "na", "nas", "pelo", "pela"};

    // Acentos do português em UTF-8 (sequências de dois bytes).
    bool HasPortugueseAccent(const std::string& s)
    {
        static const char* kAccents[] = {"\xC3\xA3", "\xC3\xB5", "\xC3\xA7", "\xC3\xA1", "\xC3\xA9", "\xC3\xAD",
                                         "\xC3\xB3", "\xC3\xBA", "\xC3\xA2", "\xC3\xAA", "\xC3\xB4", "\xC3\xA0"};
        for (const char* a : kAccents) {
            if (s.find(a) != std::string::npos) {
                return true;
            }
        }
        return false;
    }
}

namespace
{
    // Palavras curtas do português, que aparecem sozinhas como opção de diálogo.
    // Opção de uma palavra só é traduzida se for ASCII e não estiver aqui.
    const std::set<std::string> kShortPortuguese = {
        "sim", "bem", "oi", "ola", "tchau", "adeus", "ai", "ah", "ei", "hum", "pronto", "vamos", "claro",
        "certo", "legal", "obrigado", "obrigada", "sei", "ta", "tá", "nada", "agora", "aqui", "ali"};
}

LanguageVerdict JudgeOption(const std::string& text)
{
    LanguageVerdict v = JudgeLanguage(text);
    if (v.translate) {
        return v;
    }
    // Uma palavra só (com pontuação), sem acento: inglês se não for palavra curta do português.
    std::string letters;
    int words = 0;
    bool inWord = false;
    bool ascii = true;
    for (unsigned char c : text) {
        if (c >= 0x80) {
            ascii = false;
        }
        if (std::isalpha(c) && c < 0x80) {
            if (!inWord) {
                ++words;
                inWord = true;
            }
            letters.push_back(static_cast<char>(std::tolower(c)));
        } else {
            inWord = false;
        }
    }
    if (words == 1 && ascii && !letters.empty() && !kShortPortuguese.count(letters)) {
        v.translate = true;
        return v;
    }
    // Opção curta com pelo menos uma palavra inglesa e nenhuma portuguesa.
    v.translate = v.englishHits >= 1 && v.portugueseHits == 0;
    return v;
}

LanguageVerdict JudgeLanguage(const std::string& text)
{
    LanguageVerdict v;

    // Tokens: letras ASCII e apóstrofo, em minúsculas. Outros bytes separam.
    std::string word;
    auto flush = [&] {
        if (word.empty()) {
            return;
        }
        if (kEnglish.count(word)) {
            ++v.englishHits;
        }
        if (kPortuguese.count(word)) {
            ++v.portugueseHits;
        }
        word.clear();
    };
    for (unsigned char c : text) {
        if (std::isalpha(c) && c < 0x80) {
            word.push_back(static_cast<char>(std::tolower(c)));
        } else if (c == '\'' && !word.empty()) {
            word.push_back('\'');
        } else {
            flush();
        }
    }
    flush();

    // Acento português é prova forte: vale mais que uma palavra.
    if (HasPortugueseAccent(text)) {
        v.portugueseHits += 3;
    }

    // Só traduz com pelo menos duas palavras inglesas e pelo menos o dobro das portuguesas.
    v.translate = v.englishHits >= 2 && v.englishHits >= 2 * v.portugueseHits;
    return v;
}

// ======================= Detecção da língua de origem =======================
#include <cstring>
#include <vector>

namespace
{
    // pl entra só como detecção de origem para bloquear: polonês nunca é origem traduzida (ver ShouldTranslate).
    enum Lang { kEn = 0, kPt, kEs, kIt, kPl, kDe, kFr, kLangCount };

    const char* const kLatinNames[kLangCount] = {"en", "pt", "es", "it", "pl", "de", "fr"};

    // Uma palavra que aparece em mais de uma lista não vota (calculado na hora).
    const std::set<std::string> kEnWords = { "i",
        "the", "and", "is", "are", "you", "to", "of", "my", "your", "it", "that", "this", "with", "for", "not",
        "be", "we", "what", "will", "have", "he", "she", "they", "was", "were", "don't", "can", "get", "out",
        "come", "here", "there", "on", "its", "but", "or", "if", "at", "from", "by", "just", "about", "let",
        "let's", "us", "our", "their", "them", "his", "her", "all", "some", "any", "more", "than", "very",
        "one", "up", "down", "into", "how", "why", "who", "when", "where", "which", "am", "has", "had", "been",
        "does", "did", "would", "should", "could", "might", "must", "an", "because", "then", "now", "okay",
        "go", "help", "i'm", "i'll", "i've", "i'd", "you're", "you'll", "you've", "it's", "that's", "there's",
        "what's", "we're", "they're", "can't", "won't", "didn't", "doesn't", "isn't", "aren't", "wasn't",
        "stay", "close", "me", "dragons", "dragon", "yes", "no", "never", "always", "again", "back", "off",
        "away", "know", "think", "see", "want", "need", "like", "tell", "take", "give", "find", "make",
        "going", "coming", "looking", "yours", "mine", "these", "those", "only", "even", "still", "too",
        "much", "many", "other", "another", "every", "after", "before", "over", "under", "again", "word",
        "road", "left", "right", "gold", "sword", "jarl", "thane", "fine", "well", "sorry", "thank", "thanks",
        "please", "welcome", "traveler", "stranger", "friend", "listen", "wait", "stop", "run", "fight"};

    const std::set<std::string> kPtWords = { "me", "te", "no", "era", "dá", "deves", "deve", "dê", "diga", "diz", "vejo", "olha", "veja", "ouça", "espere", "um",
        "de", "que", "o", "os", "um", "uma", "umas", "não", "nao", "você", "voce", "vocês", "em", "para",
        "com", "por", "eu", "se", "mas", "é", "está", "estou", "isso", "esse", "essa", "eles", "elas", "nós",
        "seu", "sua", "meu", "minha", "ele", "ela", "também", "muito", "já", "ao", "dos", "na",
        "nas", "pelo", "pela", "vou", "tem", "têm", "ter", "foi", "são", "aqui", "agora", "mais", "bem",
        "então", "ainda", "depois", "tudo", "fazer", "dizer", "sim", "lhe", "lhes", "nosso", "nossa", "deles",
        "pra", "pro", "estão", "estamos", "tenho", "tinha", "preciso", "ninguém", "alguém", "coisa", "hoje",
        "antes", "só", "obrigado", "obrigada", "senhor", "senhora", "quando", "onde", "porque", "sempre",
        "nunca", "ali", "lá", "esta", "este", "isto", "aquilo", "dragão", "dragões", "ouro", "espada",
        "preciso", "quero", "posso", "pode", "podem", "vem", "venha", "vá", "fique", "olá", "tchau", "adeus",
        "cidade", "guarda", "mim", "ti", "comigo", "contigo", "conosco", "até", "sobre", "entre", "sem",
        "depressa", "viajante", "estranho", "amigo", "amiga", "casa", "mundo", "vida", "tempo", "noite"};

    const std::set<std::string> kEsWords = { "de", "la", "que", "se", "me", "te", "en", "un", "por", "para", "no", "o", "era", "mi", "si", "hasta", "como", "tú",
        "el", "los", "las", "una", "unos", "unas", "del", "con", "sin", "pero", "como", "muy", "estás", "estoy",
        "eres", "soy", "es", "yo", "tú", "usted", "ustedes", "nosotros", "vosotros", "su", "sus", "nuestro",
        "nuestra", "esto", "eso", "ese", "aquí", "ahora", "siempre", "cuando", "donde", "quién", "qué", "cómo",
        "dónde", "cuándo", "también", "sí", "gracias", "señor", "señora", "hola", "hay", "tengo", "tiene",
        "tienes", "tienen", "puedo", "puedes", "puede", "quiero", "quieres", "hacer", "decir", "bien", "todo",
        "todos", "algo", "alguien", "nadie", "mucho", "pueblo", "vida", "hombre", "ya", "hoy", "entonces",
        "porque", "aunque", "vete", "ven", "dragón", "dragones", "han", "hemos", "fue", "fueron", "ser",
        "estar", "tener", "cuál", "oro", "espada", "ciudad", "guardia", "mí", "conmigo", "contigo", "hasta",
        "sobre", "entre", "viajante", "viajero", "extraño", "amigo", "amiga", "casa", "mundo", "tiempo",
        "noche", "mira", "oye", "escucha", "espera", "cuidado", "necesito", "debes", "debo", "vamos", "dime",
        "dónde", "estaba", "estamos", "están", "esta", "este", "ese", "esa", "otro", "otra", "nuestro", "mis",
        "tus", "lo", "les"};

    const std::set<std::string> kItWords = { "no", "o", "me", "te", "se", "i", "vicino", "resta", "troveranno", "troverà", "trovare", "lascia", "resto", "dei",
        "il", "lo", "gli", "le", "la", "di", "che", "è", "sono", "sei", "siamo", "ho", "hai", "abbiamo",
        "hanno", "non", "mi", "ti", "ci", "vi", "si", "un", "uno", "una", "per", "con", "da", "su", "tra", "fra",
        "anche", "ma", "però", "perché", "perche", "cosa", "come", "dove", "quando", "chi", "qui", "qua", "là",
        "ora", "adesso", "sempre", "mai", "molto", "tutto", "tutti", "niente", "nulla", "qualcosa", "grazie",
        "prego", "ciao", "signore", "signora", "questo", "questa", "quello", "quella", "io", "lei",
        "noi", "voi", "loro", "mio", "mia", "tuo", "tua", "suo", "sua", "nostro", "nostra", "vostro", "fare",
        "dire", "andare", "essere", "avere", "può", "posso", "voglio", "vuoi", "vado", "vai", "va", "vieni",
        "vengo", "già", "più", "così", "ancora", "allora", "dopo", "prima", "sì", "sto", "stai", "stanno",
        "stato", "era", "ero", "bene", "male", "drago", "draghi", "città", "villaggio", "guardia", "oro",
        "spada", "nel", "nella", "nei", "nelle", "del", "della", "dei", "delle", "dal", "dalla", "al", "alla",
        "alle", "agli", "sul", "sulla", "fermo", "viaggiatore", "straniero", "amico", "amica", "casa",
        "mondo", "tempo", "notte", "vita", "uomo", "ascolta", "aspetta", "attento", "attenzione", "devo",
        "devi", "dobbiamo", "dimmi", "ecco", "altro", "altra", "questi", "queste", "quei", "quelle", "miei",
        "tuoi", "suoi"};

    // Elisões italianas: l'amico, dell'oro, un'altra, c'è...
    const std::set<std::string> kItElide = {"l", "dell", "un", "c", "all", "nell", "sull", "quest", "dall",
                                            "com", "dov", "anch", "nient", "senz", "buon", "quell", "bell"};

    // Palavras de função e comuns do polonês. Sem palavras que também são inglês, português,
    // espanhol ou italiano (ex.: "on", "my", "to"): elas não votam.
    const std::set<std::string> kPlWords = { "nie", "się", "jest", "że", "jak", "ale", "już", "tylko", "być",
        "tak", "mnie", "ciebie", "jego", "jej", "nam", "wam", "pan", "pani", "dziękuję", "proszę",
        "cześć", "smok", "smoki", "miasto", "wioska", "strażnik", "złoto", "miecz", "wiem", "chcę", "mogę",
        "nic", "wszystko", "nikt", "gdzie", "kto", "czy", "może", "bardzo", "dla", "przez", "podróżniku",
        "witaj", "zostań", "idź", "teraz", "tutaj", "jeszcze", "więc", "ja", "ty", "ona", "wy", "oni", "mój",
        "twój", "tego", "tej", "bo"};

    // Palavras de função e comuns do alemão. Sem palavras que também são inglês, português, espanhol,
    // italiano ou polonês (ex.: "was", "in", "an", "am", "will", "die" fica: não existe nas outras).
    const std::set<std::string> kDeWords = { "und", "nicht", "ist", "der", "die", "sie",
        "wir", "ihr", "ein", "eine", "einen", "einem", "einer", "mit", "auf", "für", "von", "zu", "zum", "zur",
        "dem", "den", "des", "bei", "nach", "aus", "auch", "noch", "schon", "aber", "doch", "nur", "sehr",
        "hier", "dort", "wenn", "dann", "weil", "daß", "wie", "kann", "kannst", "können", "muss",
        "müssen", "soll", "sollen", "möchte", "bin", "bist", "sind", "seid", "habe", "hast", "hat", "haben",
        "sein", "war", "waren", "wird", "werden", "wurde", "nichts", "alles", "jetzt", "immer", "niemand",
        "jemand", "ihnen", "euch", "dir", "dich", "mich", "mir", "meine", "meinen", "dein", "deine",
        "kein", "keine", "euer", "eure", "über", "durch", "gegen", "ohne", "hinter", "unter", "zwischen",
        "viel", "viele", "wieder", "vielleicht", "bitte", "danke", "hallo", "tschüss", "nein", "komm", "geh",
        "warte", "sprich", "willkommen", "wer", "zeig", "drachen", "schwert", "stadt", "dorf", "wache", "reisender", "fremder", "freund"};

    // Palavras de função e comuns do francês. Sem "le", "la", "les", "un", "de", "que", "qui", "ou", "mais",
    // "bien", "va", "son", "a", "est" fora das listas que coincidem com outras línguas.
    const std::set<std::string> kFrWords = { "je", "elle", "elles", "nous", "vous", "ils", "suis", "sont",
        "ne", "pas", "et", "est", "bienvenue", "neuf", "prends", "ai", "montre", "passé", "pour", "avec", "dans", "sans", "sous", "chez", "très", "trop", "merci", "bonjour",
        "bonsoir", "monsieur", "madame", "voyageur", "étranger", "épée", "rien", "personne", "quoi", "ici",
        "maintenant", "toujours", "encore", "aussi", "déjà", "peut", "veux", "voulez", "pouvez", "faut", "allez",
        "venez", "écoutez", "attendez", "regardez", "dites", "fais", "fait", "faire", "être", "avoir", "vais",
        "ça", "cette", "ce", "ces", "votre", "notre", "leur", "leurs", "quand", "comment", "pourquoi", "parce",
        "toi", "moi", "eux", "ses", "mes", "tes", "vos", "au", "aux", "une", "bonne"};

    struct Scores
    {
        int s[kLangCount] = {};
    };

    // Lê um ponto de código UTF-8. Bytes inválidos viram U+FFFD e avançam 1.
    unsigned DecodeAt(const std::string& t, size_t& i)
    {
        const unsigned char c = static_cast<unsigned char>(t[i]);
        auto cont = [&](size_t k) -> int {
            return i + k < t.size() && (static_cast<unsigned char>(t[i + k]) & 0xC0) == 0x80
                       ? (static_cast<unsigned char>(t[i + k]) & 0x3F)
                       : -1;
        };
        if (c < 0x80) {
            ++i;
            return c;
        }
        if ((c & 0xE0) == 0xC0 && cont(1) >= 0) {
            const unsigned cp = ((c & 0x1Fu) << 6) | static_cast<unsigned>(cont(1));
            i += 2;
            return cp;
        }
        if ((c & 0xF0) == 0xE0 && cont(1) >= 0 && cont(2) >= 0) {
            const unsigned cp =
                ((c & 0x0Fu) << 12) | (static_cast<unsigned>(cont(1)) << 6) | static_cast<unsigned>(cont(2));
            i += 3;
            return cp;
        }
        if ((c & 0xF8) == 0xF0 && cont(1) >= 0 && cont(2) >= 0 && cont(3) >= 0) {
            const unsigned cp = ((c & 0x07u) << 18) | (static_cast<unsigned>(cont(1)) << 12) |
                                (static_cast<unsigned>(cont(2)) << 6) | static_cast<unsigned>(cont(3));
            i += 4;
            return cp;
        }
        ++i;
        return 0xFFFD;
    }

    void AppendUtf8(std::string& out, unsigned cp)
    {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool IsKana(unsigned cp)
    {
        if (cp == 0x30FB || cp == 0x30FC) {  // ・ e ー não contam
            return false;
        }
        return (cp >= 0x3041 && cp <= 0x3096) || (cp >= 0x30A1 && cp <= 0x30FF) || (cp >= 0xFF66 && cp <= 0xFF9F);
    }
    bool IsHangul(unsigned cp)
    {
        return (cp >= 0xAC00 && cp <= 0xD7AF) || (cp >= 0x1100 && cp <= 0x11FF) || (cp >= 0x3131 && cp <= 0x318E);
    }
    bool IsCyrillic(unsigned cp) { return cp >= 0x0400 && cp <= 0x04FF; }
    bool IsHan(unsigned cp) { return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3400 && cp <= 0x4DBF); }
    bool IsLatinLetter(unsigned cp)
    {
        return (cp < 0x80 && std::isalpha(static_cast<int>(cp))) || (cp >= 0xC0 && cp <= 0x24F && cp != 0xD7 && cp != 0xF7);
    }
    unsigned LowerLatin(unsigned cp)
    {
        if (cp < 0x80) {
            return static_cast<unsigned>(std::tolower(static_cast<int>(cp)));
        }
        if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) {
            return cp + 0x20;
        }
        // Maiúsculas polonesas da Latin Extended-A (Ą Ę Ł Ń Ś Ź Ż): a minúscula não segue o padrão par/ímpar.
        switch (cp) {
            case 0x104: return 0x105;  // Ą
            case 0x118: return 0x119;  // Ę
            case 0x141: return 0x142;  // Ł
            case 0x143: return 0x144;  // Ń
            case 0x15A: return 0x15B;  // Ś
            case 0x179: return 0x17A;  // Ź
            case 0x17B: return 0x17C;  // Ż
            default: return cp;
        }
    }

    // Formas só do chinês simplificado, só do tradicional e só do japonês.
    bool InSet(unsigned cp, const unsigned* set, size_t n)
    {
        for (size_t k = 0; k < n; ++k) {
            if (set[k] == cp) {
                return true;
            }
        }
        return false;
    }
    // 这们设说话为时见开关们吗么没问题还对会来 (simplificadas exclusivas) e outras comuns.
    const unsigned kSimp[] = {0x8FD9, 0x4EEC, 0x8BBE, 0x8BF4, 0x8BDD, 0x4E3A, 0x65F6, 0x89C1, 0x5F00, 0x5173,
                              0x5417, 0x4E48, 0x95EE, 0x9898, 0x8FD8, 0x5BF9, 0x8FD0, 0x8BA9, 0x8BA4, 0x8C22,
                              0x8C01, 0x8BF7, 0x8FC7, 0x4E1C, 0x4E50, 0x5E94, 0x5E08, 0x5E7F, 0x5F20, 0x6761,
                              0x7231, 0x79CD, 0x7EBF, 0x8F66, 0x9A6C, 0x9C7C, 0x9E1F, 0x9F99, 0x6740, 0x5934,
                              0x786E, 0x8FDB, 0x9645, 0x9886, 0x836F, 0x4E66, 0x6218, 0x8D1F, 0x8D25, 0x4F60, 0x5F3A, 0x6B22, 0x9547, 0x53D1, 0x4E24, 0x4E49};
    // Tradicional exclusivo (o japonês não escreve): 這們說為關嗎麼沒對來
    const unsigned kTrad[] = {0x9019, 0x5011, 0x8AAA, 0x70BA, 0x95DC, 0x55CE, 0x9EBC, 0x6C92, 0x5C0D, 0x4F86};
    // Formas japonesas (shinjitai e kokuji) que o chinês simplificado não usa.
    const unsigned kJaOnly[] = {0x95A2, 0x6226, 0x56F3, 0x5727, 0x5BFE, 0x8FBC, 0x5186, 0x6B69, 0x4F53, 0x5CA9,
                                0x7D9A, 0x5909, 0x9054, 0x6E80, 0x9332, 0x5C71};
    // Palavras de função do chinês (também fora das formas simplificadas exclusivas).
    const unsigned kZhFunc[] = {0x7684, 0x4E86, 0x662F, 0x6211, 0x4E0D, 0x5728, 0x6709, 0x4ED6, 0x5979, 0x5427,
                                0x5462, 0x5417, 0x4EEC, 0x8FD9, 0x90A3, 0x4EC0, 0x4E48, 0x4F60, 0x8BF7, 0x5230};

    const char* ClassifyScript(const std::string& text, bool& handled)
    {
        handled = false;
        int cyr = 0, kana = 0, hangul = 0, han = 0, latin = 0, simp = 0, trad = 0, jaOnly = 0, zhFunc = 0;
        for (size_t i = 0; i < text.size();) {
            const unsigned cp = DecodeAt(text, i);
            if (IsCyrillic(cp)) {
                ++cyr;
            } else if (IsKana(cp)) {
                ++kana;
            } else if (IsHangul(cp)) {
                ++hangul;
            } else if (IsHan(cp)) {
                ++han;
                simp += InSet(cp, kSimp, sizeof(kSimp) / sizeof(kSimp[0])) ? 1 : 0;
                trad += InSet(cp, kTrad, sizeof(kTrad) / sizeof(kTrad[0])) ? 1 : 0;
                jaOnly += InSet(cp, kJaOnly, sizeof(kJaOnly) / sizeof(kJaOnly[0])) ? 1 : 0;
                zhFunc += InSet(cp, kZhFunc, sizeof(kZhFunc) / sizeof(kZhFunc[0])) ? 1 : 0;
            } else if (IsLatinLetter(cp)) {
                ++latin;
            }
        }
        if (cyr + kana + hangul + han == 0) {
            return "unknown";  // só latim (ou nada): decide quem chamou
        }
        handled = true;
        if (cyr >= 2 && cyr >= latin && kana + hangul + han == 0) {
            return "ru";
        }
        if (hangul >= 1 && kana == 0 && cyr == 0 && hangul >= han) {
            return "ko";
        }
        if (kana >= 1 && hangul == 0 && cyr == 0) {
            if (simp > 0 || trad > 0) {
                return "unknown";  // kana com forma chinesa: não é japonês de fato
            }
            return "ja";
        }
        if (han >= 2 && kana == 0 && hangul == 0 && cyr == 0 && han >= latin) {
            if (trad > 0) {
                return "unknown";
            }
            if (jaOnly > 0 && simp == 0) {
                return "ja";
            }
            if (jaOnly == 0 && (simp > 0 || zhFunc >= 2 || (zhFunc >= 1 && han >= 4))) {
                return "zh";
            }
        }
        return "unknown";
    }

    // Pesa as quatro línguas latinas.
    Scores ScoreLatin(const std::string& text)
    {
        Scores sc;
        const std::set<std::string>* lists[kLangCount] = {&kEnWords, &kPtWords, &kEsWords, &kItWords, &kPlWords,
                                                          &kDeWords, &kFrWords};
        bool hasTilde = false, hasPtMark = false, hasEsMark = false, hasItMark = false, hasPlMark = false;
        bool hasDeMark = false, hasFrMark = false;

        std::string word;
        auto flushWord = [&]() {
            if (word.empty()) {
                return;
            }
            std::string w = word;
            word.clear();
            // Elisão italiana: l'amico, dell'oro, c'è.
            const size_t ap = w.find('\'');
            if (ap != std::string::npos) {
                const std::string head = w.substr(0, ap);
                const std::string tail = w.substr(ap + 1);
                if (!tail.empty() && kItElide.count(head)) {
                    sc.s[kIt] += 1;
                    w = tail;
                } else if (!tail.empty()) {
                    // Contrações inglesas: it's, don't, you'll, Jarl's.
                    static const char* kSuffix[] = {"s", "t", "ll", "re", "ve", "m", "d"};
                    for (const char* suf : kSuffix) {
                        if (tail == suf && !head.empty()) {
                            sc.s[kEn] += 1;
                            return;
                        }
                    }
                } else {
                    w = head;  // apóstrofo final solto
                }
            }
            int owner = -1;
            int owners = 0;
            for (int l = 0; l < kLangCount; ++l) {
                if (lists[l]->count(w)) {
                    owner = l;
                    ++owners;
                }
            }
            if (owners == 1) {
                sc.s[owner] += 1;
            }
        };

        for (size_t i = 0; i < text.size();) {
            const unsigned cp = DecodeAt(text, i);
            if (cp == 0xE3 || cp == 0xF5 || cp == 0xC3 || cp == 0xD5) {
                hasTilde = true;
            }
            if (cp == 0xE2 || cp == 0xEA || cp == 0xF4 || cp == 0xE7 || cp == 0xC2 || cp == 0xCA || cp == 0xD4 ||
                cp == 0xC7) {
                hasPtMark = true;
            }
            if (cp == 0xF1 || cp == 0xD1 || cp == 0xBF || cp == 0xA1) {
                hasEsMark = true;
            }
            if (cp == 0xE8 || cp == 0xEC || cp == 0xF2 || cp == 0xF9 || cp == 0xC8 || cp == 0xCC || cp == 0xD2 ||
                cp == 0xD9) {
                hasItMark = true;
            }
            // Letras que só o polonês usa entre as línguas latinas daqui: ą ę ł ń ś ź ż.
            if (cp == 0x105 || cp == 0x119 || cp == 0x142 || cp == 0x144 || cp == 0x15B || cp == 0x17A ||
                cp == 0x17C) {
                hasPlMark = true;
            }
            // Alemão: umlauts e ß (nenhuma das outras línguas daqui usa).
            if (cp == 0xE4 || cp == 0xF6 || cp == 0xFC || cp == 0xDF || cp == 0xC4 || cp == 0xD6 || cp == 0xDC) {
                hasDeMark = true;
            }
            // Francês: œ, û, ë, î (o português e o italiano usam pouco ou nada disso).
            if (cp == 0x153 || cp == 0x152 || cp == 0xFB || cp == 0xEB || cp == 0xEE || cp == 0xDB || cp == 0xCB ||
                cp == 0xCE) {
                hasFrMark = true;
            }
            if (IsLatinLetter(cp)) {
                AppendUtf8(word, LowerLatin(cp));
            } else if ((cp == '\'' || cp == 0x2019) && !word.empty() && i < text.size() &&
                       IsLatinLetter(static_cast<unsigned char>(text[i]))) {
                word.push_back('\'');
            } else {
                flushWord();
            }
        }
        flushWord();

        if (hasTilde) {
            sc.s[kPt] += 2;
        }
        if (hasPtMark) {
            sc.s[kPt] += 1;
        }
        if (hasEsMark) {
            sc.s[kEs] += 2;
        }
        if (hasItMark) {
            sc.s[kIt] += 1;
        }
        if (hasPlMark) {
            sc.s[kPl] += 2;
        }
        if (hasDeMark) {
            sc.s[kDe] += 2;
        }
        if (hasFrMark) {
            sc.s[kFr] += 2;
        }
        return sc;
    }

    // Língua latina vencedora, ou -1. Vence com 2+ sinais e o dobro do segundo.
    int PickLatin(const Scores& sc)
    {
        int best = -1;
        int bestScore = 0;
        int second = 0;
        for (int l = 0; l < kLangCount; ++l) {
            if (sc.s[l] > bestScore) {
                second = bestScore;
                bestScore = sc.s[l];
                best = l;
            } else if (sc.s[l] > second) {
                second = sc.s[l];
            }
        }
        if (best < 0 || bestScore < 2 || bestScore < 2 * second) {
            return -1;
        }
        return best;
    }

    std::string NormalizeTarget(const char* t)
    {
        std::string out;
        if (!t) {
            return out;
        }
        for (const char* p = t; *p && *p != '-' && *p != '_'; ++p) {
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*p))));
        }
        return out;
    }
}

const char* DetectSourceLanguage(const std::string& text)
{
    bool handled = false;
    const char* script = ClassifyScript(text, handled);
    if (handled) {
        return script;
    }
    const int l = PickLatin(ScoreLatin(text));
    return l < 0 ? "unknown" : kLatinNames[l];
}

bool HasForeignLatinWord(const std::string& text)
{
    const std::set<std::string>* foreign[] = {&kPtWords, &kEsWords, &kItWords, &kDeWords, &kFrWords};
    std::string word;
    auto isForeign = [&](const std::string& w) {
        if (kEnWords.count(w)) {
            return false;
        }
        for (const std::set<std::string>* list : foreign) {
            if (list->count(w)) {
                return true;
            }
        }
        return false;
    };
    for (size_t i = 0; i <= text.size(); ++i) {
        const bool letter = i < text.size() && std::isalpha(static_cast<unsigned char>(text[i]));
        if (letter) {
            word.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(text[i]))));
            continue;
        }
        if (!word.empty() && isForeign(word)) {
            return true;
        }
        word.clear();
    }
    return false;
}

bool ShouldTranslate(const std::string& text, const char* targetLang)
{
    const std::string target = NormalizeTarget(targetLang);
    static const char* kTargets[] = {"en", "pt", "es", "it", "ru", "ja", "zh", "ko", "pl", "de", "fr"};
    bool known = false;
    for (const char* k : kTargets) {
        known = known || target == k;
    }
    if (!known) {
        return false;
    }
    const char* src = DetectSourceLanguage(text);
    // Polonês não é origem: não há mod original em polonês, e não existe par pl-en. Texto em polonês fica como está.
    if (std::strcmp(src, "unknown") == 0 || std::strcmp(src, "pl") == 0 || target == src) {
        return false;
    }
    // Sinal claro da língua de destino na linha, com origem fraca: deixa como está.
    bool handled = false;
    ClassifyScript(text, handled);
    if (!handled) {
        const Scores sc = ScoreLatin(text);
        int srcIdx = -1, tgtIdx = -1;
        for (int l = 0; l < kLangCount; ++l) {
            if (target == kLatinNames[l]) {
                tgtIdx = l;
            }
            if (std::strcmp(src, kLatinNames[l]) == 0) {
                srcIdx = l;
            }
        }
        if (tgtIdx >= 0 && srcIdx >= 0 && sc.s[tgtIdx] >= 1 && sc.s[srcIdx] < 3) {
            return false;
        }
    }
    return true;
}
