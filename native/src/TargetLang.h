#pragma once

// Língua de destino deste pacote. Um pacote por língua: troque só esta linha (ou defina
// DAT_TARGET_LANG na compilação) para gerar outro pacote. Códigos: en pt es it ru ja zh ko pl de fr.
#ifndef DAT_TARGET_LANG
#define DAT_TARGET_LANG "pt"
#endif

namespace dat
{
    inline constexpr const char* kTargetLang = DAT_TARGET_LANG;
}
