#include "../data/input.h"
#include "../data/cache.h"
#include "../data/config.h"
#include <atomic>

namespace
{
    constexpr unsigned QUEUE = 32;
    input::KeyEvent s_queue[QUEUE];
    std::atomic<unsigned> s_head{ 0 }, s_tail{ 0 };
    Every s_padTimer;
    bool s_padLatch = false;
}

namespace input
{
    void OnKeyboard(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDownBefore, BOOL isUpNow)
    {
        if (isUpNow) return;
        const unsigned head = s_head.load();
        if (head - s_tail.load() >= QUEUE) return;
        s_queue[head % QUEUE] = { static_cast<int>(key), wasDownBefore != FALSE };
        s_head.store(head + 1);
    }

    bool Pop(KeyEvent& e)
    {
        const unsigned tail = s_tail.load();
        if (tail == s_head.load()) return false;
        e = s_queue[tail % QUEUE];
        s_tail.store(tail + 1);
        return true;
    }

    // вызов по хэшу: в разных версиях natives.h имя этого натива отличается
    bool UsingKeyboard() { return invoke<BOOL>(0xA571D46727E2B718, 2) != 0; }

    bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

    bool PadComboPressed()
    {
        const int a = cfg::o.padButton1, b = cfg::o.padButton2;
        if (b == 0 || !s_padTimer.Due(cfg::o.timing.padPollMs)) return false;

        // вторая кнопка проверяется, только если зажата первая
        const bool down = (a == 0 || PAD::IS_DISABLED_CONTROL_PRESSED(2, a))
                          && PAD::IS_DISABLED_CONTROL_PRESSED(2, b)
                          && !UsingKeyboard();
        const bool pressed = down && !s_padLatch;
        s_padLatch = down;
        return pressed;
    }
}
