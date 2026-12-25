#pragma once

// Filtro de idioma por texto (frase a frase). Decide se um texto é inglês e deve ser
// traduzido. Regra do projeto: na dúvida, NÃO traduz. Texto já em português (falas vanilla
// em PT-BR, traduções oficiais) nunca passa.

#include <string>

struct LanguageVerdict
{
    bool translate{false};  // true só com evidência clara de inglês
    int englishHits{0};     // palavras de função do inglês encontradas
    int portugueseHits{0};  // palavras de função do português + acentos
};

LanguageVerdict JudgeLanguage(const std::string& text);

// Opções de diálogo: como JudgeLanguage, mas aceita uma palavra inglesa curta (ex.: "Problem?").
LanguageVerdict JudgeOption(const std::string& text);

// ---- Detecção da língua de origem (8 línguas de origem + polonês só para bloquear) ----
// Devolve "en", "pt", "es", "it", "ru", "ja", "zh", "ko", "pl" ou "unknown". Na dúvida: "unknown".
// Escrita primeiro (cirílico = ru; kana = ja; hangul = ko; só ideogramas = zh ou ja pelos
// caracteres que só uma escreve), depois listas de palavras para en, es, it, pt, pl.
// Chinês tradicional e kana com forma simplificada ficam "unknown" (o modelo lê só simplificado).
// "pl" nunca é origem traduzida: ShouldTranslate o bloqueia (não há mod original em polonês).
const char* DetectSourceLanguage(const std::string& text);

// true se o texto tem uma palavra que só pt, es, it, de ou fr usam (ex.: "te"). Frase ASCII com isso
// não é inglês, mesmo sem votos suficientes no detector.
bool HasForeignLatinWord(const std::string& text);

// true só se a origem detectada for uma das 8 línguas de origem, diferente da língua de destino, e a
// linha não tiver sinal claro da língua de destino. targetLang: "en","pt","pt-BR","es","it",
// "ru","ja","zh","zh-CN","ko","pl" (maiúsculas e sufixo de região são aceitos). Destino
// desconhecido = false. "unknown" e origem "pl" nunca são traduzidos.
bool ShouldTranslate(const std::string& text, const char* targetLang);
