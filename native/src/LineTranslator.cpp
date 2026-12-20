#include "LineTranslator.h"

#include "Engine.h"

#include <spdlog/spdlog.h>

bool LineTranslator::Start(const std::wstring& helperExe, const std::wstring& pluginDir, const std::wstring& logDir)
{
    if (m_running) {
        return true;
    }
    dat::engine::Init(helperExe, pluginDir, logDir);
    m_stop = false;
    m_running = true;
    m_thread = std::thread(&LineTranslator::Worker, this);
    return true;
}

void LineTranslator::Stop()
{
    {
        std::lock_guard lock(m_mutex);
        if (!m_running) {
            return;
        }
        m_stop = true;
    }
    m_cv.notify_all();
    if (m_thread.joinable()) {
        m_thread.join();
    }
    dat::engine::Shutdown();
    m_running = false;
}

void LineTranslator::Enqueue(std::string source, std::string sourceLang, std::string targetLang, DoneFn done)
{
    {
        std::lock_guard lock(m_mutex);
        if (!m_running || m_stop) {
            return;
        }
        m_queue.push_back(Request{std::move(source), std::move(sourceLang), std::move(targetLang), std::move(done)});
    }
    m_cv.notify_one();
}

void LineTranslator::Worker()
{
    while (true) {
        Request req;
        {
            std::unique_lock lock(m_mutex);
            m_cv.wait(lock, [this] { return m_stop || !m_queue.empty(); });
            if (m_queue.empty()) {
                break;  // m_stop e fila vazia
            }
            req = std::move(m_queue.front());
            m_queue.pop_front();
        }

        const std::string key = req.sourceLang + '>' + req.targetLang + '\x1f' + req.source;
        std::string translated;
        bool cached = false;
        bool recentlyFailed = false;
        {
            std::lock_guard lock(m_mutex);
            if (auto it = m_cache.find(key); it != m_cache.end()) {
                translated = it->second;
                cached = true;
            } else if (auto f = m_failed.find(key); f != m_failed.end()) {
                recentlyFailed = std::chrono::steady_clock::now() - f->second < std::chrono::minutes(5);
            }
        }

        if (!cached && !recentlyFailed) {
            if (dat::engine::Translate(req.sourceLang, req.targetLang, req.source, translated)) {
                std::lock_guard lock(m_mutex);
                m_cache.emplace(key, translated);
                m_failed.erase(key);
            } else {
                translated.clear();
                std::lock_guard lock(m_mutex);
                const auto now = std::chrono::steady_clock::now();
                std::erase_if(m_failed, [now](const auto& e) { return now - e.second >= std::chrono::minutes(5); });
                m_failed[key] = now;
            }
        }

        if (req.done) {
            req.done(req.source, translated);
        }
    }
}
