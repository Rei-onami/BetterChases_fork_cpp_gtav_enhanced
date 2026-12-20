#include "../data/cache.h"

namespace
{
    unsigned s_frame = 1;
    int      s_now = 0;

    template <typename T> struct Lazy
    {
        unsigned frame = 0;
        T value{};
        template <typename F> T Get(F read)
        {
            if (frame != s_frame) { value = read(); frame = s_frame; }
            return value;
        }
    };

    Lazy<Player>  s_player;
    Lazy<Ped>     s_ped;
    Lazy<Vehicle> s_vehicle;
    Lazy<Vector3> s_pos;
    Lazy<int>     s_wanted;
}

namespace cache
{
    void NewFrame() { ++s_frame; s_now = MISC::GET_GAME_TIMER(); }
    int  Now() { return s_now; }

    Player PlayerId() { return s_player.Get([] { return PLAYER::PLAYER_ID(); }); }
    Ped    PlayerPed() { return s_ped.Get([] { return PLAYER::PLAYER_PED_ID(); }); }

    Vehicle PlayerVehicle()
    {
        return s_vehicle.Get([]() -> Vehicle {
            const Ped ped = PlayerPed();
            return PED::IS_PED_IN_ANY_VEHICLE(ped, FALSE) ? PED::GET_VEHICLE_PED_IS_IN(ped, FALSE) : 0;
            });
    }

    Vector3 PlayerPos()
    {
        return s_pos.Get([] { return ENTITY::GET_ENTITY_COORDS(PlayerPed(), FALSE); });
    }

    int Wanted() { return s_wanted.Get([] { return PLAYER::GET_PLAYER_WANTED_LEVEL(PlayerId()); }); }
}
