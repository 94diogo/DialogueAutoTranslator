#pragma once

// Motor de tradução por pares de modelos, com o inglês como língua-pivô.
// Cada par ("en-pt", "ko-en"...) tem a sua pasta models\<par>\ e o seu helper (dat_translator.exe)
// com a sua configuração models\<par>\<par>.yml. No máximo 3 helpers vivos: sai o usado há mais tempo.
// Só a thread de trabalho do LineTranslator chama Translate.

#include <string>
#include <string_view>
#include <vector>

namespace dat::engine
{
    inline constexpr std::size_t kMaxLoadedPairs = 3;

    // Rota entre duas línguas, como lista de pares na ordem de uso:
    //   origem == destino -> vazia (nada a traduzir)
    //   origem == en      -> {"en-T"}
    //   destino == en     -> {"S-en"}
    //   senão             -> {"S-en", "en-T"} (a saída do primeiro alimenta o segundo)
    std::vector<std::string> RoutePairs(std::string_view source, std::string_view target);

    // helperExe: dat_translator.exe. pluginDir: pasta que contém models\. logDir: onde ficam os logs de erro do helper.
    void Init(std::wstring helperExe, std::wstring pluginDir, std::wstring logDir);

    // Traduz uma linha de source para target. Falso se a rota é vazia ou algum modelo falhou/falta.
    bool Translate(std::string_view source, std::string_view target, const std::string& text, std::string& out);

    // Para todos os helpers.
    void Shutdown();
}
