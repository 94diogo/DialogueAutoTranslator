#include <cstdio>
#include "LanguageGate.h"
int main() {
    struct C { const char* t; bool e; };
    const C cs[] = {
        {"Let me help you carry those heavy sacks.", true},
        {"Hold still, I am almost finished with the bandage.", true},
        {"Você não devia ter voltado para cá.", false},
        {"Eu sei onde o ouro está escondido.", false},
        {"Take care of the horse, it has been a long road.", true},
        {"Quem te mandou para esta caverna?", false},
        {"Why did you come back to this village?", true},
        {"Okay, let's go.", true},
    };
    int f = 0;
    for (auto& c : cs) { auto v = JudgeLanguage(c.t); bool ok = v.translate == c.e; if (!ok) ++f; std::printf("%s [en=%d pt=%d] %s\n", ok ? "OK  " : "FAIL", v.englishHits, v.portugueseHits, c.t); }
    std::printf("%d falha(s) de 8\n", f);
    return f;
}
