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
#include <cctype>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <spdlog/sinks/basic_file_sink.h>
#include <thread>
#include <unordered_set>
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
        if (std::string(dat::kTargetLang) != "en") {
            g_translator.Enqueue("Hello.", "en", dat::kTargetLang, [](const std::string&, const std::string&) {});
        }
    }

    // Língua de origem do texto ("en", "ko"...) ou vazio = não traduzir. Usa o detector multilíngue
    // do LanguageGate: nunca traduz o que já está na língua do pacote, e "unknown" fica como está.
    // Frase curta ou sem palavras comuns (ex.: "Citizen.", "Saadia, dear?") não passa no detector
    // por palavras. Texto só em ASCII com letras é tratado como inglês, a língua do jogo base.
    bool IsAsciiEnglishLike(const std::string& text)
    {
        int letters = 0;
        for (const unsigned char c : text) {
            if (c >= 0x80) {
                return false;
            }
            if (std::isalpha(c)) {
                ++letters;
            }
        }
        return letters >= 3;
    }

    std::string SourceLanguageOf(const std::string& text, const char* kind)
    {
        const std::string detected = DetectSourceLanguage(text);
        if (detected == "unknown") {
            // Fallback: frase curta em inglês (o detector não tem palavras suficientes). Frase ASCII que
            // tem palavra de outra língua latina ("te", "luchar"...) não entra aqui: senão um texto em
            // espanhol ou português vai para en->destino e sai traduzido de novo.
            if (IsAsciiEnglishLike(text) && !HasForeignLatinWord(text)) {
                return "en";
            }
            logs::debug("pulado [{}] nao detectado texto='{}'", kind, text);
            return {};
        }
        if (!ShouldTranslate(text, dat::kTargetLang)) {
            // Debug: o hook chama isto a cada mensagem da UI, então em info lotaria o log.
            logs::debug("pulado [{}] ja esta na lingua do pacote texto='{}'", kind, text);
            return {};
        }
        return detected;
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
    // Saídas já traduzidas: o menu chama o hook a cada mensagem da UI e lê o texto que o próprio hook
    // trocou. Sem esta lista, uma saída que parece inglês é traduzida de novo e a frase degrada.
    std::mutex g_producedMutex;
    std::unordered_set<std::string> g_produced;
    constexpr size_t kProducedMax = 20000;

    std::optional<std::string> TranslateNow(const std::string& text, const char* kind)
    {
        {
            std::lock_guard<std::mutex> lock(g_producedMutex);
            if (g_produced.count(text)) {
                return std::nullopt;
            }
        }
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
        {
            std::lock_guard<std::mutex> lock(g_producedMutex);
            if (g_produced.size() >= kProducedMax) {
                g_produced.clear();
            }
            g_produced.insert(ptBr);
        }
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

    // Traduz as respostas (NAM1, responseText) do tópico que está começando. A legenda é montada a
    // partir desse texto logo depois do kTopicBegin, então trocar aqui faz a legenda já sair em
    // português. Também cobre falas de NPC para NPC que aparecem como legenda.
    void TranslateTopicResponses(RE::FormID a_formID)
    {
        auto* topic = RE::TESForm::LookupByID<RE::TESTopicInfo>(a_formID);
        if (!topic) {
            return;
        }
        RE::TESTopicInfo::TESResponseList buf{};
        auto* list = topic->GetResponseList(&buf);
        if (!list) {
            return;
        }
        for (auto* response = list->head; response; response = response->next) {
            const std::string src = response->responseText.c_str();
            if (src.empty()) {
                continue;
            }
            if (const auto ptBr = TranslateNow(src, "resposta-legenda")) {
                response->responseText = ptBr->c_str();
            }
        }
    }

    // Hook no construtor de DialogueItem (RELOCATION 34413/35220). O DialogueItem copia o texto das
    // respostas (DialogueResponse::text) que a legenda usa; traduzir aqui, logo depois da cópia,
    // faz a legenda já sair em português. Chamado uma vez por fala.
    using DialogueItemCtorFn = RE::DialogueItem* (*)(RE::DialogueItem*, RE::TESQuest*, RE::TESTopic*, RE::TESTopicInfo*, RE::TESObjectREFR*);
    DialogueItemCtorFn g_dialogueItemCtor = nullptr;

    void TranslateDialogueItemResponses(RE::DialogueItem* a_item)
    {
        if (!a_item) {
            return;
        }
        BeginMessageBudget();
        int count = 0;
        for (auto* response : a_item->responses) {
            if (!response) {
                continue;
            }
            const std::string src = response->text.c_str();
            ++count;
            if (src.empty()) {
                continue;
            }
            if (const auto ptBr = TranslateNow(src, "resposta-item")) {
                response->text = ptBr->c_str();
            }
        }
        logs::info("DialogueItem: {} resposta(s) processada(s)", count);
    }

    RE::DialogueItem* DialogueItemCtorHook(RE::DialogueItem* a_self, RE::TESQuest* a_quest, RE::TESTopic* a_topic,
                                           RE::TESTopicInfo* a_info, RE::TESObjectREFR* a_speaker)
    {
        auto* result = g_dialogueItemCtor(a_self, a_quest, a_topic, a_info, a_speaker);
        TranslateDialogueItemResponses(result ? result : a_self);
        return result;
    }

    // Gancho em TESTopicInfo::GetResponseList: a fala lê a lista que esta função devolve (a legenda da
    // conversa sai daí, não do DialogueItem). Cada resposta é traduzida antes de voltar para o chamador.
    // Prólogo: 40 55 56 57 41 54 (push rbp/rsi/rdi/r12): 6 bytes são instruções inteiras.
    using GetResponseListFn = RE::TESTopicInfo::TESResponseList* (*)(RE::TESTopicInfo*, RE::TESTopicInfo::TESResponseList*);
    GetResponseListFn g_getResponseList = nullptr;

    RE::TESTopicInfo::TESResponseList* GetResponseListHook(RE::TESTopicInfo* a_self, RE::TESTopicInfo::TESResponseList* a_list)
    {
        auto* result = g_getResponseList(a_self, a_list);
        if (!result) {
            return result;
        }
        BeginMessageBudget();
        for (auto* response = result->head; response; response = response->next) {
            const std::string src = response->responseText.c_str();
            if (src.empty()) {
                continue;
            }
            if (const auto ptBr = TranslateNow(src, "resposta-lista")) {
                response->responseText = ptBr->c_str();
            }
        }
        return result;
    }

    void InstallResponseListHook()
    {
        REL::Relocation<std::uintptr_t> fn{ RELOCATION_ID(25083, 25626) };
        const auto addr = fn.address();
        constexpr std::size_t kSteal = 6;
        std::uint8_t original[kSteal]{};
        std::memcpy(original, reinterpret_cast<const void*>(addr), kSteal);
        const std::uint8_t expected[kSteal] = {0x40, 0x55, 0x56, 0x57, 0x41, 0x54};
        if (std::memcmp(original, expected, kSteal) != 0) {
            logs::error("GetResponseList: prologo inesperado, gancho não instalado");
            return;
        }
        auto* stub = static_cast<std::uint8_t*>(SKSE::GetTrampoline().allocate(kSteal + 14));
        std::memcpy(stub, original, kSteal);
        stub[kSteal + 0] = 0xFF;  // jmp qword ptr [rip+0]
        stub[kSteal + 1] = 0x25;
        std::memset(stub + kSteal + 2, 0, 4);
        const std::uint64_t back = addr + kSteal;
        std::memcpy(stub + kSteal + 6, &back, 8);
        g_getResponseList = reinterpret_cast<GetResponseListFn>(stub);
        fn.write_branch<5>(&GetResponseListHook, true);
        logs::info("hook do GetResponseList instalado (6 bytes copiados)");
    }

    void InstallDialogueItemHook()
    {
        // O prólogo do construtor é: 48 8B C4 (mov rax,rsp) | 48 89 48 08 (mov [rax+8],rcx) | ...
        // O salto de 5 bytes cairia no meio da segunda instrução, então o original é copiado à mão
        // para um trampolim de 7 bytes (instruções inteiras, sem RIP-relativo) seguido de salto de volta.
        REL::Relocation<std::uintptr_t> ctor{ RELOCATION_ID(34413, 35220) };
        const auto addr = ctor.address();
        constexpr std::size_t kSteal = 7;
        std::uint8_t original[kSteal]{};
        std::memcpy(original, reinterpret_cast<const void*>(addr), kSteal);
        if (original[0] != 0x48 || original[1] != 0x8B || original[2] != 0xC4) {
            logs::error("DialogueItem: prólogo inesperado, gancho não instalado");
            return;
        }
        auto* stub = static_cast<std::uint8_t*>(SKSE::GetTrampoline().allocate(kSteal + 14));
        std::memcpy(stub, original, kSteal);
        stub[kSteal + 0] = 0xFF;  // jmp qword ptr [rip+0]
        stub[kSteal + 1] = 0x25;
        std::memset(stub + kSteal + 2, 0, 4);
        const std::uint64_t back = addr + kSteal;
        std::memcpy(stub + kSteal + 6, &back, 8);
        g_dialogueItemCtor = reinterpret_cast<DialogueItemCtorFn>(stub);
        ctor.write_branch<5>(&DialogueItemCtorHook, true);  // o stub devolvido pelo SKSE não é usado
        logs::info("hook do DialogueItem instalado (7 bytes copiados)");
    }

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

        static void StartFrameScan()
        {
            std::thread([]() {
                for (;;) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(150));
                    if (scanPending.exchange(true)) {
                        continue;  // a tarefa anterior ainda não rodou
                    }
                    if (auto* task = SKSE::GetTaskInterface()) {
                        task->AddTask([]() {
                            ScanTick();
                            scanPending.store(false);
                        });
                    } else {
                        scanPending.store(false);
                    }
                }
            }).detach();
        }

        static inline std::atomic<bool> scanPending{false};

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
                if (sm->subtitles.empty()) {
                    // Sem legenda na tela: a próxima fala (mesmo a mesma frase) é tratada de novo.
                    loggedSubtitles.clear();
                }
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
                    // A legenda já traduzida não entra no log nem na fila de novo.
                    loggedSubtitles.insert(*ptBr);
                }
            }
        }

        // Varredura periódica da lista de legendas: pega falas sem evento de tópico (conversa entre
        // NPCs ao lado do jogador). Uma tarefa por vez, agendada de uma thread de fundo: reagendar a
        // tarefa dentro dela mesma travou o jogo (01:57).
        static void ScanTick()
        {
            BeginMessageBudget();
            LogSubtitles();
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
            InstallDialogueItemHook();
            InstallResponseListHook();
            DialogueProbe::StartFrameScan();
            StartTranslator();
        }
    }
}

// SKSEPluginLoad = SKSE_PLUGIN_LOAD (SKSE/Interfaces.h): exporta SKSEPlugin_Load com extern "C".
SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
    InitializeLog();
    SKSE::InitInfo info{};
    info.trampoline = true;
    info.trampolineSize = 4096;
    SKSE::Init(a_skse, info);
    SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
    logs::info("DialogueAutoTranslator sonda carregada");
    return true;
}
