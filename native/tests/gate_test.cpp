// Teste do filtro de idioma. Build: ver native/tests/README (cl /std:c++20 /EHsc).
#include <cstdio>
#include <string>
#include <vector>

#include "LanguageGate.h"

struct Case
{
    const char* text;
    bool expectTranslate;
};

int main()
{
    const std::vector<Case> cases = {
        // Português vanilla de Whiterun: NÃO deve ser traduzido.
        {"Bem, me parece que você teve uma bela jornada, Uthgerd. Mas você demorou mais que o normal. Comecei a pensar que talvez não voltasse mais...", false},
        {"Dá-me o ouro que me deves.", false},
        {"Vá para casa, a tempestade chegará em breve.", false},
        {"Você vem conosco ou não?", false},
        // Inglês de mod: deve ser traduzido.
        {"Stay close to me, or the dragons will find you.", true},
        {"Fine. Get out of my sight.", true},
        {"Are you going to help us rebuild the mill?", true},
        {"The guards are coming, we must leave now.", true},
        {"Stop looking at me like that, it is rude.", true},
        // Casos limítrofes: na dúvida, não traduz.
        {"Ha ha ha ha ha ha ha!", false},
        {"Ok.", false},
        {"Yes.", false},
        {"", false},
    };

    int failures = 0;
    for (const auto& c : cases) {
        const LanguageVerdict v = JudgeLanguage(c.text);
        const bool ok = (v.translate == c.expectTranslate);
        if (!ok) {
            ++failures;
        }
        std::printf("%s [en=%d pt=%d translate=%d] %s\n", ok ? "OK  " : "FAIL", v.englishHits, v.portugueseHits,
                    v.translate ? 1 : 0, c.text);
    }
    std::printf("\n%d falha(s) de %zu\n", failures, cases.size());
    return failures == 0 ? 0 : 1;
}
