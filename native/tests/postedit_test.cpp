// Teste de paridade: pós-edição C++ x postedit_v2.js (Node).
// Entrada: postedit_ref.tsv, uma linha por frase: "<pt bruto>\t<pt-BR esperado>".
// Build: cl /nologo /std:c++20 /EHsc /utf-8 /I ..\src postedit_test.cpp ..\src\PostEdit.cpp /Fe:postedit_test.exe
#include "PostEdit.h"

#include <fstream>
#include <iostream>
#include <string>

int main()
{
    std::ifstream in("postedit_ref.tsv", std::ios::binary);
    if (!in) {
        std::cout << "arquivo postedit_ref.tsv nao encontrado\n";
        return 2;
    }
    std::string line;
    int total = 0;
    int failures = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const size_t tab = line.find('\t');
        if (tab == std::string::npos) {
            continue;
        }
        const std::string raw = line.substr(0, tab);
        const std::string expected = line.substr(tab + 1);
        const std::string got = PostEditPtBr(raw);
        ++total;
        if (got != expected) {
            ++failures;
            std::cout << "DIF  bruto:    " << raw << "\n     esperado: " << expected << "\n     C++:      " << got
                      << "\n";
        }
    }
    std::cout << (total - failures) << " de " << total << " iguais ao JavaScript\n";
    return failures == 0 ? 0 : 1;
}
