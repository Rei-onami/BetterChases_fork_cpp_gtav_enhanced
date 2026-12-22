// peds.h - общий снимок педов и кэш сведений о копах для всех модулей.
#pragma once
#include <vector>
#include "../inc/natives.h"

namespace peds
{
    struct Info
    {
        Ped     ped = 0;
        bool    cop = false;
        bool    human = false;
        Vector3 pos{};         // кэшированная позиция на момент снимка
    };

    enum class Unit { None, Ground, Air, Boat };

    struct Cop
    {
        Ped     ped = 0;
        Vector3 pos{};
        float   heading = 0.0f;        // угол поворота копа (градусы)
        bool    alive = false;
        Vehicle unit = 0;              // его машина (текущая или последняя), если на ходу
        Unit    kind = Unit::None;
        bool noCommandeer = false;
        int  drivingStyleApplied = -1; // последняя применённая маска стиля вождения (-1 = не выставлено)
        int     updatedAt = 0;         // 0 = сведений ещё нет
    };

    const std::vector<Info>& All();
    std::vector<Cop>& Cops();
    bool       CopsReady();
    const Cop* FindCop(Ped ped);

    void Update();
}

