#include "../data/ui.h"
#include "../inc/natives.h"
#include <cstring>

namespace
{
    // В разных версиях natives.h координаты этих двух функций передаются
    // либо как (x, y), либо как Vector2. Подходящий вариант выбирает компилятор.
    template <typename T>
    auto rectCall(int, T x, T y, T w, T h, int r, int g, int b, int a)
        -> decltype(GRAPHICS::DRAW_RECT(x, y, w, h, r, g, b, a, FALSE))
    { GRAPHICS::DRAW_RECT(x, y, w, h, r, g, b, a, FALSE); }

    template <typename T>
    auto rectCall(long, T x, T y, T w, T h, int r, int g, int b, int a)
        -> decltype(GRAPHICS::DRAW_RECT({ x, y }, w, h, r, g, b, a, FALSE))
    { GRAPHICS::DRAW_RECT({ x, y }, w, h, r, g, b, a, FALSE); }

    template <typename T>
    auto textCall(int, T x, T y) -> decltype(HUD::END_TEXT_COMMAND_DISPLAY_TEXT(x, y, 0))
    { HUD::END_TEXT_COMMAND_DISPLAY_TEXT(x, y, 0); }

    template <typename T>
    auto textCall(long, T x, T y) -> decltype(HUD::END_TEXT_COMMAND_DISPLAY_TEXT({ x, y }, 0))
    { HUD::END_TEXT_COMMAND_DISPLAY_TEXT({ x, y }, 0); }
}

namespace ui
{
    void Rect(float x, float y, float w, float h, Color c)
    {
        rectCall(0, (x + w * 0.5f) / 1280.0f, (y + h * 0.5f) / 720.0f,
                      w / 1280.0f, h / 720.0f, c.r, c.g, c.b, c.a);
    }

    void Text(const char* s, float x, float y, float scale, Color c, float wrapWidth, bool center)
    {
        HUD::SET_TEXT_FONT(0);
        HUD::SET_TEXT_SCALE(0.0f, scale);
        HUD::SET_TEXT_COLOUR(c.r, c.g, c.b, c.a);
        if (center) HUD::SET_TEXT_CENTRE(TRUE);
        if (wrapWidth > 0.0f)
        {
            const float left = center ? x - wrapWidth * 0.5f : x;
            HUD::SET_TEXT_WRAP(left / 1280.0f, (left + wrapWidth) / 1280.0f);
        }

        // один кусок текста в игре - не больше 99 байт, длинные строки режем
        size_t len = std::strlen(s);
        HUD::BEGIN_TEXT_COMMAND_DISPLAY_TEXT(len > 99 ? "CELL_EMAIL_BCON" : "STRING");
        while (len > 0)
        {
            size_t n = len > 99 ? 99 : len;
            char part[100];
            std::memcpy(part, s, n);
            part[n] = '\0';
            HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(part);
            s += n;
            len -= n;
        }
        textCall(0, x / 1280.0f, y / 720.0f);
    }
}
