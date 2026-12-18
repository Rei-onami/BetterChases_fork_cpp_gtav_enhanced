// input.h - клавиатура (события ScriptHookV) и комбинация на геймпаде.
#pragma once
#include <windows.h>

namespace input
{
    void OnKeyboard(DWORD key, WORD repeats, BYTE scanCode, BOOL isExtended,
                    BOOL isWithAlt, BOOL wasDownBefore, BOOL isUpNow);

    struct KeyEvent { int vk; bool repeat; };
    bool Pop(KeyEvent& e);        // следующее нажатие из очереди
    bool Held(int vk);
    bool UsingKeyboard();         // играют с клавиатуры/мыши, а не с геймпада
    bool PadComboPressed();       // true один раз на каждое нажатие комбинации
}
