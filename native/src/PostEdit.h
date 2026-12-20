#pragma once

#include <string>

// Pós-edição pt-PT -> pt-BR da saída do Bergamot. Mesmas regras de
// research/runtimes/bergamot/postedit_v2.js, portadas para C++.
std::string PostEditPtBr(const std::string& text);

// Pós-edição por língua de destino. "pt" / "pt-BR" aplica PostEditPtBr; as outras línguas
// devolvem o texto sem mudança (ainda sem regras: lacuna conhecida).
std::string PostEdit(const std::string& text, const char* targetLang);
