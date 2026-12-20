#pragma once

// Fila de traduções numa thread própria: o jogo nunca espera a tradução. Quem traduz é o Engine
// (pares de modelos, pivô em inglês). Cache por (origem, destino, texto).

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

class LineTranslator
{
public:
    // Chamado na thread de trabalho. translated vazio = não traduziu (rota vazia, modelo ausente ou falha).
    using DoneFn = std::function<void(const std::string& source, const std::string& translated)>;

    // helperExe: dat_translator.exe. pluginDir: pasta com models\<par>\<par>.yml. logDir: logs de erro do helper.
    bool Start(const std::wstring& helperExe, const std::wstring& pluginDir, const std::wstring& logDir);
    void Stop();

    // sourceLang: código da língua do texto ("en", "ko"...); targetLang: língua de saída (TARGET_LANG do pacote).
    void Enqueue(std::string source, std::string sourceLang, std::string targetLang, DoneFn done);

private:
    struct Request
    {
        std::string source;
        std::string sourceLang;
        std::string targetLang;
        DoneFn done;
    };

    void Worker();

    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<Request> m_queue;
    std::unordered_map<std::string, std::string> m_cache;
    // Textos que falharam: não voltam ao motor por 5 min (evita recarregar o modelo a cada mensagem).
    std::unordered_map<std::string, std::chrono::steady_clock::time_point> m_failed;
    bool m_stop{false};
    bool m_running{false};
};
