// witnesses.h - копы, которые видят игрока и постепенно его узнают.
#pragma once
#include <vector>
#include "../inc/natives.h"

namespace witnesses
{
    struct Witness
    {
        Ped    ped = 0;
        float  distance = 0.0f;
        double recognition = 0.0;          // узнаёт лицо прямо сейчас, %
        double vehicleRecognition = 0.0;   // узнаёт машину прямо сейчас, %
        double spotted = 0.0;              // накоплено по лицу, 0..100
        double vehicleSpotted = 0.0;       // накоплено по машине, 0..100
        Vector3 lastKnown{};               // для ордеров
        bool   hasLastKnown = false;
    };

    void Update();     // каждый кадр; опрос идёт раз в WitnessMs

    // для модуля ордеров: искать и без звёзд, с поправкой на сходство описания
    void SetWarrantSearch(bool active, float pedMatch, float vehicleMatch);

    std::vector<Witness>& Cops();
    double MaxRecognition(bool vehicle = false);
    void DrawDebug();  // отладочная табличка, включается в меню
}
