// hud.h - значки погони и ордеров. Модули погони/ордеров только заполняют state.
#pragma once

namespace hud
{
    enum class VehicleKind { None, Car, Bike, Boat, Plane, Heli };

    struct State
    {
        bool pitAuthorized = false;
        bool lethalAuthorized = false;
        bool pedWarrant = false;                       // есть ордер на этого персонажа
        VehicleKind vehicleWarrant = VehicleKind::None; // ордер на текущую машину
        bool showSpotted = false;
        double spotted = 0.0;                          // 0..100
    };

    extern State state;

    void Draw(bool preview);   // preview: показать всё, чтобы настроить позиции
}
