#include "../data/notify.h"
#include "../data/cache.h"
#include "../data/config.h"
#include <deque>
#include <string>

namespace
{
    struct Note { std::string title, text; int until; };
    struct BigMsg { std::string text; ui::Color color; };

    std::deque<Note> s_notes;
    std::deque<std::string> s_hints;
    std::deque<BigMsg> s_big;
    int s_hintUntil = 0;
    int s_bigUntil = 0;

    constexpr int NOTE_MS = 7000, HINT_MS = 5000, BIG_MS = 3000;
    constexpr size_t MAX_NOTES = 3, MAX_QUEUE = 8;
}

namespace notify
{
    void Notice(const char* title, const char* text)
    {
        if (s_notes.size() >= MAX_NOTES) s_notes.pop_front();
        s_notes.push_back({ title, text, cache::Now() + NOTE_MS });
    }

    void Hint(const char* text)
    {
        for (const std::string& h : s_hints) if (h == text) return;
        if (s_hints.size() < MAX_QUEUE) s_hints.push_back(text);
    }

    void Big(const char* text, ui::Color color)
    {
        if (s_big.size() < MAX_QUEUE) s_big.push_back({ text, color });
    }

    void Draw()
    {
        const int now = cache::Now();

        // Рассчитываем прозрачность фона из настройки INI (60% от базовой ui::BLACK.a)
        const int pct = cfg::o.notifyBgOpacity < 0 ? 0 : cfg::o.notifyBgOpacity > 100 ? 100 : cfg::o.notifyBgOpacity;
        const ui::Color bg{ ui::BLACK.r, ui::BLACK.g, ui::BLACK.b, (ui::BLACK.a * pct) / 100 };

        // уведомления: снизу вверх над радаром
        while (!s_notes.empty() && now >= s_notes.front().until) s_notes.pop_front();
        float bottom = 540.0f;
        for (auto it = s_notes.rbegin(); it != s_notes.rend(); ++it)
        {
            float lines = 1.0f + static_cast<float>(it->text.size() / 36);
            for (size_t p = it->text.find("~n~"); p != std::string::npos; p = it->text.find("~n~", p + 3))
                lines += 1.0f;
            const float h = 28.0f + lines * 18.0f;
            const float top = bottom - h;
            ui::Rect(18, top, 250, h, bg);
            ui::Rect(18, top, 4, h, ui::BLUE);
            ui::Text(it->title.c_str(), 28, top + 3, 0.30f, ui::GOLD);
            ui::Text(it->text.c_str(), 28, top + 24, 0.28f, ui::WHITE, 232);
            bottom = top - 6.0f;
        }

        // подсказки: по одной
        if (!s_hints.empty())
        {
            if (s_hintUntil == 0) s_hintUntil = now + HINT_MS;
            if (now >= s_hintUntil) { s_hints.pop_front(); s_hintUntil = 0; }
            else
            {
                const float h = 14.0f + (1.0f + static_cast<float>(s_hints.front().size() / 40)) * 20.0f;
                ui::Rect(18, 18, 280, h, bg);
                ui::Text(s_hints.front().c_str(), 26, 23, 0.32f, ui::WHITE, 265);
            }
        }

        // большое сообщение
        if (!s_big.empty())
        {
            if (s_bigUntil == 0)
            {
                s_bigUntil = now + BIG_MS;
                AUDIO::PLAY_SOUND_FRONTEND(-1, "CHECKPOINT_NORMAL", "HUD_MINI_GAME_SOUNDSET", TRUE);
            }
            if (now >= s_bigUntil) { s_big.pop_front(); s_bigUntil = 0; }
            else
            {
                ui::Rect(390, 150, 500, 64, bg);
                ui::Rect(390, 210, 500, 4, s_big.front().color);
                ui::Text(s_big.front().text.c_str(), 640, 160, 0.8f, s_big.front().color, 0, true);
            }
        }
    }
}
