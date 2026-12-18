// notify.h - замена уведомлений, подсказок и больших сообщений игры.
#pragma once
#include "ui.h"

namespace notify
{
    void Notice(const char* title, const char* text);   // слева над радаром
    void Hint(const char* text);                        // слева сверху, по очереди
    void Big(const char* text, ui::Color color);        // крупно по центру
    void Draw();                                        // каждый кадр
}
