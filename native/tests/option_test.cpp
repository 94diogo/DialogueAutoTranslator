// Teste das opções de diálogo curtas (JudgeOption).
// Build: cl /nologo /std:c++20 /EHsc /utf-8 /I ..\src option_test.cpp ..\src\LanguageGate.cpp /Fe:option_test.exe
#include "LanguageGate.h"

#include <cstdio>

int main()
{
    struct Case
    {
        const char* text;
        bool translate;
    };
    const Case cases[] = {
        {"Problem?", true},        // inglês, uma palavra
        {"Go away.", true},        // inglês curto
        {"Okay, let's go.", true}, // inglês
        {"Sim", false},            // português curto
        {"Não", false},            // português com acento
        {"Bem.", false},           // português curto
        {"Você vai?", false},      // português
        {"Eu sei", false},         // português
        {"Tchau!", false},         // português curto
        {"", false},               // vazio
    };
    int failures = 0;
    for (const auto& c : cases) {
        const bool got = JudgeOption(c.text).translate;
        if (got != c.translate) {
            ++failures;
        }
        std::printf("%s  esperado=%d obtido=%d  '%s'\n", got == c.translate ? "OK  " : "FAIL", c.translate, got,
                    c.text);
    }
    std::printf("%d falha(s) de %zu\n", failures, sizeof(cases) / sizeof(cases[0]));
    return failures;
}
