// chase.h - текущая погоня: длительность, эскалация, разрешения.
#pragma once
#include "config.h"
#include "report.h"

namespace chase
{
    struct Record     // то, что ордера (этап 5) сохраняют и восстанавливают
    {
        bool fleeing[4] = {};
        bool crime[cfg::CRIME_COUNT] = {};
        bool pit = false;
        bool lethal = false;
        int       duration = 0;    // игровые минуты
        long long start = 0;       // игровые минуты, 0 = не начиналась
    };

    void    Update();              // каждый кадр
    Record& Current();
    bool    Active();
    Record  Merge(const Record& a, const Record& b);
    void    Restore(const Record& r);   // продолжить старую погоню
    void    SetBusting(bool value);     // сдаётся: не эскалировать

    // применить последствия нарушения; false - ничего нового оно не даёт
    bool Raise(Report& r, int wantedLevel, bool pit, bool lethal, bool backup);
}
