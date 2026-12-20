// cache.h - кэш кадра и таймеры "перерывов".
// Значения запрашиваются у игры только при первом обращении в кадре.
// Если к ним никто не обращался, натив не вызывается вообще.
#pragma once
#include "../inc/natives.h"   // ScriptHookV SDK

namespace cache
{
    void    NewFrame();        // один раз в начале каждого кадра
    int     Now();             // игровое время, мс
    Player  PlayerId();
    Ped     PlayerPed();
    Vehicle PlayerVehicle();   // 0, если пешком
    Vector3 PlayerPos();       // позиция игрока, кэшируется на текущий кадр
    int     Wanted();          // звёзды
}
// Пропуск опросов по времени: if (timer.Due(cfg::o.timing.xxxMs)) { ... }
struct Every
{
    int next = 0;
    bool Due(int intervalMs)
    {
        const int now = cache::Now();
        // вторая проверка: таймер игры мог сброситься после загрузки сейва
        if (now < next && next - now <= intervalMs) return false;
        next = now + intervalMs;
        return true;
    }
};