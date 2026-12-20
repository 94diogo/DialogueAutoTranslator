// Sonda de viabilidade (Fase 1, passo 2). Não traduz nada.
// Observa o diálogo e grava no log:
//  - as opções da conversa (MenuTopicManager::dialogueList), quando o menu de diálogo abre;
//  - o início de cada fala (TESTopicInfoEvent) e as legendas ativas (SubtitleManager::subtitles).
// Os headers do CommonLibSSE-NG não mostram uma função virtual de "opção" nem de "legenda",
// por isso a sonda usa event sinks e leitura de estado, sem vfunc nem patch de código.

#include "PCH.h"

#include "LanguageGate.h"
#include "Engine.h"
#include "TargetLang.h"
#include "LineTranslator.h"
#include "PostEdit.h"

#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <optional>
#include <set>
#include <spdlog/sinks/basic_file_sink.h>
#include <vector>

namespace
{
    // Tradutor (dat_translator.exe + modelo). Fica vivo até o jogo fechar.
    LineTranslator g_translator;

    // Pasta "DialogueAutoTranslator" ao lado da DLL: helper, modelo e configuração.
    std::wstring PluginDir()
    {
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&PluginDir), &self);
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(self, path, MAX_PATH);
        std::wstring dll(path);
        return dll.substr(0, dll.find_last_of(L'\\')) + L"\\DialogueAutoTranslator";
    }

    void StartTranslator()
    {
        const std::wstring dir = PluginDir();
        std::wstring logDir;
        if (auto dirPath = logs::log_directory()) {
            logDir = dirPath->wstring();
        }
        g_translator.Start(dir + L"\\dat_translator.exe", dir, logDir);
        // Aquece o par inglês -> idioma do pacote na thread de trabalho: o primeiro carregamento do
        // modelo leva ~1,5 s e, sem isso, a primeira fala da partida estoura o tempo de espera.
        g_translator.Enqueue("Hello.", "en", dat::kTargetLang, [](const std::string&, const std::string&) {});
    }

    // Língua de origem do texto ("en", "ko"...) ou vazio = não traduzir. Usa o detector multilíngue
    // do LanguageGate: nunca traduz o que já está na língua do pacote, e "unknown" fica como está.
    std::string SourceLanguageOf(const std::string& text, const char* kind)
    {
        if (!ShouldTranslate(text, dat::kTargetLang)) {
            // Debug: o hook chama isto a cada mensagem da UI, então em info lotaria o log.
            logs::debug("pulado [{}] ja esta na lingua do pacote ou nao detectado texto='{}'", kind, text);
            return {};
        }
        const std::string lang = DetectSourceLanguage(text);
        if (lang == "unknown") {
            return {};
        }
        return lang;
    }

    // Troca o texto da legenda ativa no próprio jogo: a legenda vanilla e o Floating Subtitles
    // passam a mostrar a tradução, porque leem esta mesma lista.
    void ReplaceSubtitle(const std::string& original, const std::string& translated)
    {
        auto* sm = RE::SubtitleManager::GetSingleton();
        if (!sm) {
            return;
        }
        int changed = 0;
        {
            RE::BSSpinLockGuard guard(sm->lock);
            for (auto& subtitle : sm->subtitles) {
                if (subtitle.subtitle == original.c_str()) {
                    subtitle.subtitle = translated.c_str();
                    ++changed;
                }
            }
        }
        logs::info("legenda trocada: {} ocorrencia(s)", changed);
        if (changed == 0) {
            // Diagnóstico: quais legendas estavam na lista e se a caixa de diálogo estava aberta.
            const bool dialogueOpen = RE::UI::GetSingleton()->IsMenuOpen(RE::DialogueMenu::MENU_NAME);
            logs::info("sem ocorrencia: menu de dialogo aberto={} original='{}'", dialogueOpen, original);
            RE::BSSpinLockGuard guard(sm->lock);
            int index = 0;
            for (const auto& subtitle : sm->subtitles) {
                logs::info("  lista[{}] texto='{}' distancia={}", index++, subtitle.subtitle.c_str(), subtitle.targetDistance);
            }
        }
    }

    // Limites de espera na thread do jogo. Cada mensagem da UI tem um orçamento total (não por fala),
    // e depois de vários tempos esgotados seguidos o tradutor é ignorado por um tempo (disjuntor):
    // um helper travado não pode congelar o menu a cada mensagem.
    using Clock = std::chrono::steady_clock;
    constexpr auto kMessageBudget = std::chrono::milliseconds(1500);
    constexpr auto kWaitPerLine = std::chrono::milliseconds(1500);
    constexpr auto kMinUsefulWait = std::chrono::milliseconds(50);
    constexpr int kTimeoutsToTrip = 3;
    constexpr auto kTripDuration = std::chrono::seconds(30);
    // Atômicos: o hook e os eventos de tópico podem rodar em threads diferentes.
    std::atomic<long long> g_tripUntil{0};
    std::atomic<int> g_consecutiveTimeouts{0};
    Clock::time_point ToTime(long long ticks) { return Clock::time_point(Clock::duration(ticks)); }
    long long ToTicks(Clock::time_point p) { return p.time_since_epoch().count(); }

    // Orçamento por mensagem, guardado por thread: a espera de uma mensagem não é renovada por outra thread.
    thread_local long long t_budgetEnd = 0;
    void BeginMessageBudget()
    {
        t_budgetEnd = ToTicks(Clock::now() + kMessageBudget);
    }

    // Traduz um texto e espera o resultado, dentro do orçamento da mensagem. Chamado na thread do
    // jogo, antes de o menu ou a legenda desenharem o texto. Devolve vazio quando o texto não é
    // inglês, quando o orçamento acabou ou quando o tradutor não respondeu a tempo. Texto sem
    // tradução fica para a próxima mensagem (não entra no cache).
    std::optional<std::string> TranslateNow(const std::string& text, const char* kind)
    {
        const std::string sourceLang = SourceLanguageOf(text, kind);
        if (sourceLang.empty() || dat::engine::RoutePairs(sourceLang, dat::kTargetLang).empty()) {
            return std::nullopt;
        }
        const auto now = Clock::now();
        if (now < ToTime(g_tripUntil.load())) {
            return std::nullopt;  // disjuntor aberto: não espera nada
        }
        const auto budgetEnd = ToTime(t_budgetEnd);
        if (now >= budgetEnd) {
            logs::debug("orcamento da mensagem esgotado [{}]", kind);
            return std::nullopt;
        }
        auto promise = std::make_shared<std::promise<std::string>>();
        auto future = promise->get_future();
        g_translator.Enqueue(text, sourceLang, dat::kTargetLang, [promise](const std::string&, const std::string& out) {
            promise->set_value(out);
        });
        const auto remaining = std::min(kWaitPerLine, std::chrono::duration_cast<std::chrono::milliseconds>(budgetEnd - now));
        if (remaining < kMinUsefulWait) {
            return std::nullopt;  // sobrou pouco orçamento: não é falha do tradutor, fica para a próxima mensagem
        }
        if (future.wait_for(remaining) != std::future_status::ready) {
            const int timeouts = ++g_consecutiveTimeouts;
            logs::info("sem traducao a tempo [{}] texto='{}' (seguidos={})", kind, text, timeouts);
            if (timeouts >= kTimeoutsToTrip) {
                g_tripUntil.store(ToTicks(Clock::now() + kTripDuration));
                g_consecutiveTimeouts.store(0);
                logs::warn("tradutor sem resposta: ignorado por {} s", kTripDuration.count());
            }
            return std::nullopt;
        }
        g_consecutiveTimeouts.store(0);
        const std::string raw = future.get();
        if (raw.empty()) {
            logs::info("sem traducao [{}] {}->{} texto='{}'", kind, sourceLang, dat::kTargetLang, text);
            return std::nullopt;
        }
        // Pós-edição do idioma de destino (PostEdit): corrige nomes do mundo do jogo e, no chinês,
        // a pontuação. Para português, aplica a correção PT-BR (o modelo en-pt sai em pt-PT).
        const std::string ptBr = PostEdit(raw, dat::kTargetLang);
        if (ptBr == raw) {
            logs::info("traducao [{}] original='{}' -> '{}'", kind, text, ptBr);
        } else {
            logs::info("traducao [{}] original='{}' -> '{}' (bruto='{}')", kind, text, ptBr, raw);
        }
        return ptBr;
    }

    // Na conversa a fala do NPC não passa pela lista de legendas. O menu de diálogo monta uma cópia
    // de cada resposta (DialogueResponse::text) antes de mostrar a caixa; é essa cópia que se troca,
    // igual às opções (Dialogue::topicText). Respeita o orçamento da mensagem.
    void TranslateMenuTexts()
    {
        auto* mgr = RE::MenuTopicManager::GetSingleton();
        if (!mgr || !mgr->dialogueList) {
            return;
        }
        for (auto* option : *mgr->dialogueList) {
            if (!option) {
                continue;
            }
            if (const auto ptBr = TranslateNow(option->topicText.c_str(), "opcao")) {
                option->topicText = ptBr->c_str();
            }
            for (auto* response : option->responses) {
                if (!response) {
                    continue;
                }
                const std::string src = response->text.c_str();
                if (const auto ptBr = TranslateNow(src, "resposta")) {
                    response->text = ptBr->c_str();
                }
            }
        }
    }

    // Hook na vtable do DialogueMenu, slot 04 (ProcessMessage). O jogo chama esse slot para cada
    // mensagem da UI (abrir, atualizar), antes de montar o texto na tela: traduzir aqui faz a primeira
    // abertura já sair traduzida. Mesma técnica do Dynamic Dialogue Replacer (vtable, não código).
    class DialogueMenuHook final : public RE::DialogueMenu
    {
    public:
        static void Install()
        {
            REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_DialogueMenu[0] };
            _ProcessMessage = vtbl.write_vfunc(0x4, &DialogueMenuHook::ProcessMessageHook);
            logs::info("hook do DialogueMenu instalado (vtable slot 04)");
        }

    private:
        using ProcessMessageFn = decltype(&RE::DialogueMenu::ProcessMessage);
        static inline REL::Relocation<ProcessMessageFn> _ProcessMessage;

        RE::UI_MESSAGE_RESULTS ProcessMessageHook(RE::UIMessage& a_message)
        {
            BeginMessageBudget();
            if (auto* mgr = RE::MenuTopicManager::GetSingleton(); mgr && mgr->dialogueList) {
                for (auto* option : *mgr->dialogueList) {
                    if (!option) {
                        continue;
                    }
                    if (const auto ptBr = TranslateNow(option->topicText.c_str(), "opcao")) {
                        option->topicText = ptBr->c_str();
                    }
                    for (auto* response : option->responses) {
                        if (!response) {
                            continue;
                        }
                        const std::string src = response->text.c_str();
                        if (const auto ptBr = TranslateNow(src, "resposta")) {
                            response->text = ptBr->c_str();
                        }
                    }
                }
            }
            return _ProcessMessage(this, a_message);
        }
    };

    void InitializeLog()
    {
        auto path = logs::log_directory();
        if (!path) {
            return;
        }
        *path /= "DialogueAutoTranslator-probe.log";
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
        auto log = std::make_shared<spdlog::logger>("global log"s, std::move(sink));
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(log));
        spdlog::set_pattern("[%H:%M:%S:%e] %v"s);
    }

    // Vive a vida toda do jogo: os sinks do engine guardam ponteiro cru e nunca são removidos.
    class DialogueProbe final :
        public RE::BSTEventSink<RE::TESTopicInfoEvent>,
        public RE::BSTEventSink<RE::MenuOpenCloseEvent>
    {
    public:
        static DialogueProbe& Instance()
        {
            static DialogueProbe probe;
            return probe;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::TESTopicInfoEvent* a_event,
                                              RE::BSTEventSource<RE::TESTopicInfoEvent>*) override
        {
            if (!a_event) {
                return RE::BSEventNotifyControl::kContinue;
            }
            // Um orçamento por evento: as opções/respostas (kTopicBegin) e as legendas dividem o mesmo.
            BeginMessageBudget();
            if (a_event->type == RE::TESTopicInfoEvent::TopicInfoEventType::kTopicBegin) {
                logs::info("inicio de fala formID={:08X} stage={}", a_event->topicInfoFormID, a_event->stage);
                loggedSubtitles.clear();
                TranslateMenuTexts();
            }
            LogSubtitles();
            return RE::BSEventNotifyControl::kContinue;
        }

        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event,
                                              RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            if (!a_event) {
                return RE::BSEventNotifyControl::kContinue;
            }
            if (a_event->menuName == RE::DialogueMenu::MENU_NAME && a_event->opening) {
                BeginMessageBudget();  // orçamento próprio: o menu abre fora de um evento de tópico
                LogDialogueOptions();
            }
            return RE::BSEventNotifyControl::kContinue;
        }

    private:
        static void LogDialogueOptions()
        {
            auto* mgr = RE::MenuTopicManager::GetSingleton();
            if (!mgr || !mgr->dialogueList) {
                logs::info("opcoes: lista ausente");
                return;
            }
            int index = 0;
            for (auto* option : *mgr->dialogueList) {
                if (option) {
                    logs::info("opcao {} texto='{}' neverSaid={}", index, option->topicText.c_str(), option->neverSaid);
                    if (const auto ptBr = TranslateNow(option->topicText.c_str(), "opcao")) {
                        option->topicText = ptBr->c_str();
                    }
                }
                ++index;
            }
            logs::info("opcoes: {} no total", index);
        }

        // Uma legenda pode aparecer em vários eventos e em mais de uma entrada da lista:
        // grava cada texto só uma vez por fala (a lista é esvaziada no início de cada fala).
        static void LogSubtitles()
        {
            auto* sm = RE::SubtitleManager::GetSingleton();
            if (!sm) {
                return;
            }
            std::vector<std::string> fresh;
            {
                RE::BSSpinLockGuard guard(sm->lock);
                for (const auto& subtitle : sm->subtitles) {
                    std::string text = subtitle.subtitle.c_str();
                    if (loggedSubtitles.insert(text).second) {
                        logs::info("legenda texto='{}' distancia={}", text, subtitle.targetDistance);
                        fresh.push_back(std::move(text));
                    }
                }
            }
            // Fora do lock: a espera pela tradução não pode travar a lista de legendas.
            for (const auto& text : fresh) {
                if (const auto ptBr = TranslateNow(text, "legenda")) {
                    ReplaceSubtitle(text, *ptBr);
                }
            }
        }

        static inline std::set<std::string> loggedSubtitles;
    };

    void RegisterProbes()
    {
        auto* sink = &DialogueProbe::Instance();
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESTopicInfoEvent>(sink);
        }
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(sink);
        }
        logs::info("sondas de dialogo registradas (kDataLoaded)");
    }

    void OnMessage(SKSE::MessagingInterface::Message* a_msg)
    {
        if (a_msg->type == SKSE::MessagingInterface::kDataLoaded) {
            RegisterProbes();
            DialogueMenuHook::Install();
            StartTranslator();
        }
    }
}

// SKSEPluginLoad = SKSE_PLUGIN_LOAD (SKSE/Interfaces.h): exporta SKSEPlugin_Load com extern "C".
SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    InitializeLog();
    SKSE::Init(a_skse, false);
    SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
    logs::info("DialogueAutoTranslator sonda carregada");
    return true;
}
