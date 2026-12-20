#include "Engine.h"

#include <windows.h>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <memory>
#include <set>

namespace dat::engine
{
    namespace
    {
        // Texto para uma linha do protocolo: quebras viram \n (barra + n); CR some.
        std::string EscapeLine(const std::string& in)
        {
            std::string out;
            out.reserve(in.size());
            for (char c : in) {
                if (c == '\n') {
                    out += "\\n";
                } else if (c != '\r') {
                    out.push_back(c);
                }
            }
            return out;
        }

        // Um processo dat_translator.exe com um modelo. Uma linha entra, uma linha sai.
        class Helper
        {
        public:
            ~Helper() { Stop(); }

            bool Start(const std::wstring& exe, const std::wstring& config, const std::wstring& workDir,
                       const std::wstring& stderrLog)
            {
                SECURITY_ATTRIBUTES sa{};
                sa.nLength = sizeof(sa);
                sa.bInheritHandle = TRUE;

                HANDLE inRead = nullptr, inWrite = nullptr, outRead = nullptr, outWrite = nullptr;
                if (!CreatePipe(&inRead, &inWrite, &sa, 0) || !CreatePipe(&outRead, &outWrite, &sa, 0)) {
                    spdlog::error("motor: falha ao criar pipes ({})", GetLastError());
                    return false;
                }
                SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
                SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);

                HANDLE err = CreateFileW(stderrLog.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                                         FILE_ATTRIBUTE_NORMAL, nullptr);
                if (err == INVALID_HANDLE_VALUE) {
                    err = nullptr;
                }

                STARTUPINFOW si{};
                si.cb = sizeof(si);
                si.dwFlags = STARTF_USESTDHANDLES;
                si.hStdInput = inRead;
                si.hStdOutput = outWrite;
                si.hStdError = err ? err : outWrite;

                PROCESS_INFORMATION pi{};
                std::wstring cmd = L"\"" + exe + L"\" \"" + config + L"\"";
                std::vector<wchar_t> buf(cmd.begin(), cmd.end());
                buf.push_back(L'\0');
                const BOOL ok = CreateProcessW(exe.c_str(), buf.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                               nullptr, workDir.c_str(), &si, &pi);
                CloseHandle(inRead);
                CloseHandle(outWrite);
                if (err) {
                    CloseHandle(err);
                }
                if (!ok) {
                    spdlog::error("motor: falha ao iniciar o helper ({})", GetLastError());
                    CloseHandle(inWrite);
                    CloseHandle(outRead);
                    return false;
                }
                CloseHandle(pi.hThread);
                m_process = pi.hProcess;
                m_in = inWrite;
                m_out = outRead;

                // O helper escreve "READY" quando o modelo está carregado.
                // Primeiro carregamento pode ser lento (disco, antivírus): prazo maior que o de tradução.
                std::string line;
                if (!ReadLine(line, 60000) || line != "READY") {
                    spdlog::error("motor: helper nao ficou pronto (recebido '{}')", line);
                    Stop();
                    return false;
                }
                return true;
            }

            bool Translate(const std::string& text, std::string& out)
            {
                std::string buf = EscapeLine(text);
                buf.push_back('\n');
                DWORD written = 0;
                if (!WriteFile(m_in, buf.data(), static_cast<DWORD>(buf.size()), &written, nullptr) ||
                    written != buf.size()) {
                    return false;
                }
                return ReadLine(out);
            }

            void Stop()
            {
                // Fechar a entrada faz o helper sair do laço de leitura.
                if (m_in) {
                    CloseHandle(m_in);
                    m_in = nullptr;
                }
                if (m_process) {
                    if (WaitForSingleObject(m_process, 3000) == WAIT_TIMEOUT) {
                        TerminateProcess(m_process, 0);
                    }
                    CloseHandle(m_process);
                    m_process = nullptr;
                }
                if (m_out) {
                    CloseHandle(m_out);
                    m_out = nullptr;
                }
            }

        private:
            // Sem resposta do helper em kReadTimeoutMs, a leitura falha: quem chamou descarta o helper.
            // Sem isso, um helper travado prenderia a fila de tradução para sempre.
            bool ReadLine(std::string& out, ULONGLONG kReadTimeoutMs = 20000)
            {
                out.clear();
                char ch = 0;
                DWORD got = 0;
                const ULONGLONG start = GetTickCount64();
                while (true) {
                    DWORD avail = 0;
                    if (!PeekNamedPipe(m_out, nullptr, 0, nullptr, &avail, nullptr)) {
                        return false;
                    }
                    if (avail == 0) {
                        if (GetTickCount64() - start > kReadTimeoutMs) {
                            spdlog::error("motor: helper sem resposta em {} ms", kReadTimeoutMs);
                            return false;
                        }
                        Sleep(5);
                        continue;
                    }
                    if (!ReadFile(m_out, &ch, 1, &got, nullptr) || got == 0) {
                        return false;
                    }
                    if (ch == '\n') {
                        return true;
                    }
                    if (ch != '\r') {
                        out.push_back(ch);
                    }
                }
            }

            HANDLE m_in{nullptr};
            HANDLE m_out{nullptr};
            HANDLE m_process{nullptr};
        };

        struct Loaded
        {
            std::string pair;
            std::unique_ptr<Helper> helper;
            unsigned long long lastUse{0};
        };

        std::wstring g_exe, g_dir, g_logDir;
        std::vector<Loaded> g_loaded;
        std::set<std::string> g_unavailable;  // par sem arquivo de modelo: não tenta de novo nesta sessão
        std::map<std::string, std::chrono::steady_clock::time_point> g_startFailed;  // helper não iniciou: tenta de novo após 60 s
        unsigned long long g_tick = 0;

        std::wstring Widen(const std::string& s)
        {
            return std::wstring(s.begin(), s.end());  // pares são ASCII
        }

        Helper* Acquire(const std::string& pair)
        {
            for (auto& l : g_loaded) {
                if (l.pair == pair) {
                    l.lastUse = ++g_tick;
                    return l.helper.get();
                }
            }
            if (g_unavailable.contains(pair)) {
                return nullptr;
            }
            if (auto f = g_startFailed.find(pair); f != g_startFailed.end()) {
                if (std::chrono::steady_clock::now() - f->second < std::chrono::seconds(60)) {
                    return nullptr;
                }
                g_startFailed.erase(f);
            }
            const std::wstring cfg = g_dir + L"\\models\\" + Widen(pair) + L"\\" + Widen(pair) + L".yml";
            if (GetFileAttributesW(cfg.c_str()) == INVALID_FILE_ATTRIBUTES) {
                spdlog::warn("motor: modelo '{}' ausente", pair);
                g_unavailable.insert(pair);
                return nullptr;
            }
            if (g_loaded.size() >= kMaxLoadedPairs) {
                auto lru = std::min_element(g_loaded.begin(), g_loaded.end(),
                                            [](const Loaded& a, const Loaded& b) { return a.lastUse < b.lastUse; });
                spdlog::info("motor: descarregando '{}' (menos usado)", lru->pair);
                g_loaded.erase(lru);  // o destrutor para o helper
            }
            auto helper = std::make_unique<Helper>();
            if (!helper->Start(g_exe, cfg, g_dir, g_logDir + L"\\DialogueAutoTranslator-helper-" + Widen(pair) + L".log")) {
                g_startFailed[pair] = std::chrono::steady_clock::now();
                return nullptr;
            }
            spdlog::info("motor: modelo '{}' carregado", pair);
            g_loaded.push_back(Loaded{pair, std::move(helper), ++g_tick});
            return g_loaded.back().helper.get();
        }

        void Drop(const std::string& pair)
        {
            std::erase_if(g_loaded, [&](const Loaded& l) { return l.pair == pair; });
        }
    }

    std::vector<std::string> RoutePairs(std::string_view source, std::string_view target)
    {
        if (source.empty() || target.empty() || source == target) {
            return {};
        }
        const std::string s(source), t(target);
        if (s == "en") {
            return {"en-" + t};
        }
        if (t == "en") {
            return {s + "-en"};
        }
        return {s + "-en", "en-" + t};
    }

    void Init(std::wstring helperExe, std::wstring pluginDir, std::wstring logDir)
    {
        g_exe = std::move(helperExe);
        g_dir = std::move(pluginDir);
        g_logDir = std::move(logDir);
    }

    bool Translate(std::string_view source, std::string_view target, const std::string& text, std::string& out)
    {
        const auto route = RoutePairs(source, target);
        if (route.empty()) {
            return false;
        }
        std::string cur = text;
        for (const auto& pair : route) {
            Helper* helper = Acquire(pair);
            if (!helper) {
                return false;
            }
            std::string next;
            if (!helper->Translate(cur, next)) {
                spdlog::error("motor: conexao com o helper '{}' perdida", pair);
                Drop(pair);  // volta a carregar na próxima chamada
                return false;
            }
            cur = std::move(next);
        }
        out = std::move(cur);
        return true;
    }

    void Shutdown()
    {
        g_loaded.clear();
    }
}
