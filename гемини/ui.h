// ui.h - рисование прямоугольников и текста.
// Координаты в "виртуальном экране" 1280x720, как в оригинальном моде.
#pragma once

namespace ui
{
    struct Color { int r, g, b, a; };

    constexpr Color WHITE  { 255, 255, 255, 255 };
    constexpr Color BLACK  {   0,   0,   0, 210 };
    constexpr Color GREY   { 105, 105, 105, 220 };
    constexpr Color RED    { 160,  20,  20, 230 };
    constexpr Color GREEN  {  34, 120,  34, 230 };
    constexpr Color BLUE   {  50,  90, 180, 230 };
    constexpr Color ORANGE { 210, 110,   0, 230 };
    constexpr Color GOLD   { 200, 160,  40, 235 };

    void Rect(float x, float y, float w, float h, Color c);   // x, y - левый верхний угол

    // wrapWidth > 0: перенос строк по этой ширине; center: x - середина строки
    void Text(const char* s, float x, float y, float scale, Color c = WHITE,
              float wrapWidth = 0.0f, bool center = false);
}
