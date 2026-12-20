// Teste da detecção de língua de origem e de ShouldTranslate (8 línguas).
// Build: cl /nologo /std:c++20 /EHsc /utf-8 /I ..\src lang_test.cpp ..\src\LanguageGate.cpp ..\src\PostEdit.cpp /Fe:lang_test.exe
#include "LanguageGate.h"
#include "PostEdit.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

struct Sample
{
    const char* lang;
    const char* text;
};

static const Sample kSamples[] = {
    // Inglês
    {"en", "Stay close to me, or the dragons will find you."},
    {"en", "Fine. Get out of my sight."},
    {"en", "Are you going to help us rebuild the mill?"},
    {"en", "The guards are coming, we must leave now."},
    {"en", "I used to be an adventurer like you, then I took an arrow in the knee."},
    {"en", "What is it? Can't you see I'm busy?"},
    {"en", "You have no idea what you are getting yourself into, traveler."},
    // Português
    {"pt", "Bem, me parece que você teve uma bela jornada, Uthgerd. Mas você demorou mais que o normal."},
    {"pt", "Vá para casa, a tempestade chegará em breve."},
    {"pt", "Você vem conosco ou não?"},
    {"pt", "Eu era um aventureiro como você, até levar uma flechada no joelho."},
    {"pt", "Os guardas estão chegando, precisamos sair agora."},
    {"pt", "Fique perto de mim, ou os dragões vão encontrar você."},
    {"pt", "Não sei o que você quer, mas não tenho tempo para isso."},
    {"pt", "Dá-me o ouro que me deves."},
    // Espanhol
    {"es", "¿Qué haces aquí? No es seguro para ti."},
    {"es", "Los guardias vienen, tenemos que irnos ahora."},
    {"es", "Yo era un aventurero como tú, hasta que me dieron una flecha en la rodilla."},
    {"es", "Quédate cerca de mí, o los dragones te encontrarán."},
    {"es", "No tengo tiempo para esto, vete de aquí."},
    {"es", "¡Cuidado! El dragón está atacando el pueblo."},
    {"es", "Gracias por tu ayuda, viajero. Eres muy amable."},
    // Italiano
    {"it", "Fermo lì, viaggiatore! Cosa ti porta a Whiterun?"},
    {"it", "Ero un avventuriero come te, poi ho preso una freccia nel ginocchio."},
    {"it", "Le guardie stanno arrivando, dobbiamo andare via adesso."},
    {"it", "Non ho tempo per queste cose, vattene da qui."},
    {"it", "Resta vicino a me, o i draghi ti troveranno."},
    {"it", "Grazie per il tuo aiuto, sei molto gentile."},
    {"it", "Dov'è l'oro che mi hai promesso? Non sono uno stupido."},
    // Russo
    {"ru", "Держись ближе ко мне, или драконы найдут тебя."},
    {"ru", "Я был таким же искателем приключений, как ты, пока не получил стрелу в колено."},
    {"ru", "Стража идёт сюда, нам нужно уходить."},
    {"ru", "Что ты здесь делаешь? Здесь опасно."},
    {"ru", "Спасибо за помощь, путник."},
    {"ru", "Дракон напал на деревню!"},
    // Japonês
    {"ja", "私のそばにいなさい。さもないとドラゴンに見つかるぞ。"},
    {"ja", "昔は君のような冒険者だったんだが、膝に矢を受けてしまってな。"},
    {"ja", "衛兵が来る。今すぐここを離れなければ。"},
    {"ja", "ここで何をしているんだ？危険だぞ。"},
    {"ja", "手伝ってくれてありがとう、旅人さん。"},
    {"ja", "ドラゴンが村を襲っている！"},
    // Chinês (simplificado)
    {"zh", "靠近我，否则龙会找到你的。"},
    {"zh", "我以前也是个冒险者，直到膝盖中了一箭。"},
    {"zh", "卫兵来了，我们现在必须离开。"},
    {"zh", "你在这里做什么？这里不安全。"},
    {"zh", "谢谢你的帮助，旅行者。"},
    {"zh", "龙正在袭击村庄！"},
    // Coreano
    {"ko", "내 곁에 있어라, 그렇지 않으면 용들이 너를 찾을 것이다."},
    {"ko", "나도 한때는 너 같은 모험가였지, 무릎에 화살을 맞기 전까지는."},
    {"ko", "경비병들이 오고 있어. 지금 떠나야 해."},
    {"ko", "여기서 뭘 하는 거냐? 여긴 위험하다."},
    {"ko", "도와줘서 고맙다, 여행자여."},
    {"ko", "용이 마을을 공격하고 있다!"},
};

// Linhas curtas ou ambíguas: devem ficar "unknown" e nunca ser traduzidas.
static const char* kUnknown[] = {"", "Ok.", "Yes.", "Sí.", "Ciao!", "Hmm...", "Ha ha ha ha!", "123", "...", "Whiterun",
                                 "<Alias=Player>", "龍", "這是我們的說話"};

static const char* kTargets[] = {"en", "pt", "es", "it", "ru", "ja", "zh", "ko"};

int main()
{
    int fails = 0, total = 0;
    int perLang[8][2] = {};  // [ok, total]
    for (const auto& s : kSamples) {
        const char* got = DetectSourceLanguage(s.text);
        ++total;
        int idx = 0;
        for (int k = 0; k < 8; ++k) {
            if (!std::strcmp(kTargets[k], s.lang)) {
                idx = k;
            }
        }
        ++perLang[idx][1];
        if (std::strcmp(got, s.lang) != 0) {
            ++fails;
            std::printf("FAIL detect esperado=%s obtido=%s  %s\n", s.lang, got, s.text);
        } else {
            ++perLang[idx][0];
        }
    }
    for (int k = 0; k < 8; ++k) {
        std::printf("detect %s: %d/%d\n", kTargets[k], perLang[k][0], perLang[k][1]);
    }

    // ShouldTranslate: para cada destino, traduz toda amostra de outra língua e nunca a da própria.
    int stFails = 0, stTotal = 0;
    for (const char* target : kTargets) {
        for (const auto& s : kSamples) {
            const bool want = std::strcmp(s.lang, target) != 0;
            const bool got = ShouldTranslate(s.text, target);
            ++stTotal;
            if (got != want) {
                ++stFails;
                std::printf("FAIL ShouldTranslate alvo=%s (%s) esperado=%d obtido=%d  %s\n", target, s.lang, want,
                            got, s.text);
            }
        }
    }
    std::printf("ShouldTranslate: %d/%d\n", stTotal - stFails, stTotal);

    // Português nunca é traduzido com alvo pt (inclui as variantes de nome do alvo).
    int ptFails = 0, ptTotal = 0;
    for (const auto& s : kSamples) {
        if (std::strcmp(s.lang, "pt") != 0) {
            continue;
        }
        for (const char* t : {"pt", "pt-BR", "PT-BR", "pt_br"}) {
            ++ptTotal;
            if (ShouldTranslate(s.text, t)) {
                ++ptFails;
                std::printf("FAIL pt traduzido com alvo %s: %s\n", t, s.text);
            }
        }
    }
    std::printf("pt nunca traduzido: %d/%d\n", ptTotal - ptFails, ptTotal);

    // Unknown nunca traduz; alvo inválido nunca traduz.
    int unkFails = 0, unkTotal = 0;
    for (const char* u : kUnknown) {
        for (const char* t : kTargets) {
            ++unkTotal;
            if (ShouldTranslate(u, t)) {
                ++unkFails;
                std::printf("FAIL unknown traduzido alvo=%s: %s\n", t, u);
            }
        }
    }
    ++unkTotal;
    if (ShouldTranslate("Stay close to me, or the dragons will find you.", "xx") ||
        ShouldTranslate("Stay close to me, or the dragons will find you.", nullptr)) {
        ++unkFails;
        std::printf("FAIL alvo invalido traduziu\n");
    }
    std::printf("unknown/alvo invalido: %d/%d\n", unkTotal - unkFails, unkTotal);

    // PostEdit: pt aplica regras, outros alvos devolvem igual.
    int peFails = 0;
    const std::string raw = "Dá-me o ouro que me deves.";
    if (PostEdit(raw, "pt-BR") != PostEditPtBr(raw) || PostEdit(raw, "pt") != PostEditPtBr(raw)) {
        ++peFails;
    }
    for (const char* t : {"es", "it", "ru", "ja", "zh", "ko", "en"}) {
        if (PostEdit(raw, t) != raw) {
            ++peFails;
        }
    }
    // Nomes errados trocados e pontuação chinesa só no zh.
    if (PostEdit("河林,旅行。", "zh") != "河木镇，旅行。" || PostEdit("Hemu 마을", "ko") != "리버우드 마을" ||
        PostEdit("Welcome to Hemu.", "en") != "Welcome to Riverwood.") {
        ++peFails;
        std::printf("FAIL nomes/pontuacao\n");
    }
    std::printf("PostEdit por alvo: %s\n", peFails ? "FAIL" : "ok");

    const int all = fails + stFails + ptFails + unkFails + peFails;
    std::printf("\nlang_test: %s (detect %d/%d)\n", all == 0 ? "OK" : "FALHAS", total - fails, total);
    return all == 0 ? 0 : 1;
}
