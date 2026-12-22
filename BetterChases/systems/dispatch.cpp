#include "../data/dispatch.h"
#define NOMINMAX
#include "../data/cache.h"
#include "../data/config.h"
#include "../data/peds.h"
#include "../data/wanted.h"
#include <algorithm>
#include <vector>

namespace
{
    constexpr int RESEND_MS = 5000;

    int   s_addGround = 0, s_addAir = 0;
    int   s_ground = -1, s_air = -1;
    Every s_timer;
    Every s_resend;

    cfg::Star Limits(int level)
    {
        return level >= 1 && level <= 5 ? cfg::o.star[level - 1] : cfg::Star{ 0, 0, 0, false, false };
    }

    int MinGround(int level) { return std::max(Limits(level).groundMin, 0); }
    int MinAir(int level)    { return std::max(Limits(level).airMin, 0); }

    std::string Street()
    {
        const Vector3 pos = ENTITY::GET_ENTITY_COORDS(cache::PlayerPed(), FALSE);
        Hash street = 0, cross = 0;
        PATH::GET_STREET_NAME_AT_COORD(pos.x, pos.y, pos.z, &street, &cross);
        const char* name = HUD::GET_STREET_NAME_FROM_HASH_KEY(street);
        return std::string("~y~") + (name ? name : "") + "~w~";
    }

    void Append(Report& r, bool ground, bool air)
    {
        if (ground && air) r.text += ", backup required at " + Street() + ", requesting air unit same location";
        else if (ground)   r.text += ", backup required at " + Street();
        else if (air)      r.text += ", requesting air unit at " + Street();
    }

    void Services(int& sent, bool enable, bool resend, const int* ids, int count)
    {
        if (!resend && sent == (enable ? 1 : 0)) return;
        sent = enable;
        for (int i = 0; i < count; ++i) MISC::ENABLE_DISPATCH_SERVICE(ids[i], enable);
    }

    const int GROUND_IDS[] = { 1, 4, 6 };
    const int AIR_IDS[] = { 2, 12 };

    void RestoreServices()
    {
        if (s_ground == 0) Services(s_ground, true, false, GROUND_IDS, 3);
        if (s_air == 0)    Services(s_air, true, false, AIR_IDS, 2);
        s_ground = s_air = -1;
    }

    void StopWrecked(Vehicle veh)
    {
        const float engine = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(veh);
        if (engine <= 0) return;
        bool wrecked = engine < 500 || VEHICLE::GET_VEHICLE_BODY_HEALTH(veh) < 600;
        for (int wheel = 0; !wrecked && wheel < 6; ++wheel)
            wrecked = VEHICLE::IS_VEHICLE_TYRE_BURST(veh, wheel, false) != 0;
        if (wrecked) VEHICLE::SET_VEHICLE_UNDRIVEABLE(veh, TRUE);
    }
}

namespace dispatch
{
    void Reset()
    {
        s_addGround = s_addAir = 0;
        RestoreServices();
    }

    void RequestBackup(Report& r)
    {
        if (r.backup <= 0 && r.wanted <= r.current) return;

        const int ground = MinGround(r.current) + r.backup + s_addGround;
        const int air = MinAir(r.current) + s_addAir;

        if (r.wanted > r.current)
        {
            wanted::Set(r.wanted);
            s_addGround = std::max(ground - MinGround(r.wanted), 0);
            s_addAir = std::max(air - MinAir(r.wanted), 0);
            Append(r, s_addGround + MinGround(r.wanted) > ground, s_addAir + MinAir(r.wanted) > air);
            return;
        }

        const int max = Limits(r.current).groundMax;
        if (max >= 0 && ground > max && r.current < 5)
        {
            wanted::Set(r.current + 1);
            s_addGround = std::max(ground - MinGround(r.current + 1), 0);
            s_addAir = std::max(air - MinAir(r.current + 1), 0);
        }
        else s_addGround += r.backup;
        Append(r, r.backup > 0, false);
    }

    void Update()
    {
        if (!s_timer.Due(cfg::o.timing.dispatchMs)) return;

        const auto& chase = cfg::o.chase;
        if (!cfg::o.dispatchEnabled) RestoreServices();
        if (!cfg::o.dispatchEnabled && !chase.noCommandeering && !chase.wreckedCopsStop && !chase.copsCanOffroad) return;

        const bool filterDist = cfg::o.dispatchEnabled && cfg::o.ignoreDistantCops;
        const Vector3 playerPos = filterDist ? ENTITY::GET_ENTITY_COORDS(cache::PlayerPed(), FALSE) : Vector3{};
        const float maxDistSq = static_cast<float>(cfg::o.activeCopRadius * cfg::o.activeCopRadius);

        static std::vector<Vehicle> seen;
        seen.clear();
        int ground = 0, air = 0;

        for (peds::Cop& c : peds::Cops())
        {
            if (!c.updatedAt) continue;

            // Динамическое применение настройки DisallowCopCommandeering из INI/меню
            if (c.alive && c.noCommandeer != chase.noCommandeering)
            {
                PED::SET_PED_COMBAT_ATTRIBUTES(c.ped, 41, !chase.noCommandeering);
                c.noCommandeer = chase.noCommandeering;
            }
            const int wantOffroad = chase.copsCanOffroad ? 1 : 0;
            if (c.alive && c.offroadApplied != wantOffroad)
            {
                // Стиль вождения: 786468 (обычная погоня) vs 262144 (разрешить срезать по бездорожью/полям)
                TASK::SET_DRIVE_TASK_DRIVING_STYLE(c.ped, wantOffroad ? 786468 | 262144 : 786468);
                PED::SET_PED_COMBAT_ATTRIBUTES(c.ped, 52, wantOffroad != 0); // CA_CanDriveOnPavement / offroad
                c.offroadApplied = wantOffroad;
            }
            if (!c.unit || std::find(seen.begin(), seen.end(), c.unit) != seen.end()) continue;
            seen.push_back(c.unit);

            // Настройка WreckedCopsStopChasing из INI/меню
            if (chase.wreckedCopsStop && (c.kind == peds::Unit::Ground || c.kind == peds::Unit::Boat))
                StopWrecked(c.unit);

            // Игнорируем далёкие экипажи при подсчёте лимита диспетчера (0 лишних нативов — координаты из кэша)
            if (filterDist)
            {
                const float dx = c.pos.x - playerPos.x;
                const float dy = c.pos.y - playerPos.y;
                if (dx * dx + dy * dy > maxDistSq) continue;
            }

            if (c.kind == peds::Unit::Ground) ++ground;
            else if (c.kind == peds::Unit::Air) ++air;
        }

        if (!cfg::o.dispatchEnabled || !peds::CopsReady()) return;

        const cfg::Star limits = Limits(wanted::Level());
        const bool moreGround = limits.groundMin < 0 || ground < limits.groundMin + s_addGround;
        const bool moreAir = limits.airMin < 0 || air < limits.airMin + s_addAir;
        const bool resend = s_resend.Due(RESEND_MS);
        Services(s_ground, moreGround, resend, GROUND_IDS, 3);
        Services(s_air, moreAir, resend, AIR_IDS, 2);
    }

}
