// menu.h - меню. Пункты настроек строятся сами из cfg::Options().
#pragma once
#include <functional>

namespace menu
{
    // кнопка-действие на странице page ("" - главная), вызывать до первого Update
    void AddAction(const char* page, const char* label, std::function<void()> fn);
    void Update();        // каждый кадр: ввод и отрисовка
    bool PreviewHud();    // открыта одна из страниц HUD
}
