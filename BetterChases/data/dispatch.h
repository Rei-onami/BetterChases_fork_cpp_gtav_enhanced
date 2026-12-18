// dispatch.h - количество экипажей, подкрепление, угон и разбитые машины копов.
#pragma once
#include "report.h"

namespace dispatch
{
    void RequestBackup(Report& r);   // поднимает звёзды и дописывает текст
    void Update();                   // каждый кадр во время погони
    void Reset();                    // погоня кончилась: вернуть всё как было
}
