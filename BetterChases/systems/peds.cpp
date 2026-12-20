#include "../data/peds.h"
#include "../data/cache.h"
#include "../data/config.h"
#include <unordered_map>

namespace
{
    constexpr int IDLE_MS = 2000;      // кэш копов никому не нужен - не обновляем

    std::vector<peds::Info> s_list;
    std::vector<peds::Cop>  s_cops, s_old;
    std::unordered_map<Ped, peds::Info> s_known, s_next;   // тип педа читается один раз
    Every  s_timer;
    size_t s_cursor = 0;
    int    s_lastAsk = -100000;

    void Snapshot()
    {
        if (!s_timer.Due(cfg::o.timing.pedSnapshotMs)) return;

        int handles[1024];
        const int count = worldGetAllPeds(handles, 1024);
        const Ped player = cache::PlayerPed();

        s_list.clear();
        s_next.clear();
        s_old.swap(s_cops);
        s_cops.clear();

        for (int i = 0; i < count; ++i)
        {
            const Ped ped = handles[i];
            if (ped == player) continue;

            peds::Info info{};
            info.ped = ped;
            const auto known = s_known.find(ped);
            if (known != s_known.end())
            {
                info.cop = known->second.cop;
                info.human = known->second.human;
            }
            else
            {
                const int type = PED::GET_PED_TYPE(ped);
                info.cop = type == 6 || type == 27;          // 6 коп, 27 спецназ
                info.human = PED::IS_PED_HUMAN(ped) != 0;
            }

            // позиция нужна только людям (для фильтрации дистанции в crimes без лишних нативов)
            if (info.human)
                info.pos = ENTITY::GET_ENTITY_COORDS(ped, FALSE);

            s_list.push_back(info);
            s_next.emplace(ped, info);

            if (info.cop && info.human)
            {
                peds::Cop cop;
                cop.ped = ped;
                for (const peds::Cop& o : s_old) if (o.ped == ped) { cop = o; break; }
                cop.pos = info.pos;
                s_cops.push_back(cop);
            }
        }
        s_known.swap(s_next);
    }

    void Refresh(peds::Cop& c)
    {
        c.updatedAt = cache::Now() > 0 ? cache::Now() : 1;

        const bool exists = ENTITY::DOES_ENTITY_EXIST(c.ped) != 0;
        c.alive = exists && !ENTITY::IS_ENTITY_DEAD(c.ped, FALSE);
        Vehicle veh = 0;
        if (exists)
        {
            c.pos = ENTITY::GET_ENTITY_COORDS(c.ped, FALSE);
            c.heading = ENTITY::GET_ENTITY_HEADING(c.ped);
            veh = PED::GET_VEHICLE_PED_IS_IN(c.ped, TRUE);   // текущая или последняя
            if (veh && (!ENTITY::DOES_ENTITY_EXIST(veh) || !VEHICLE::IS_VEHICLE_DRIVEABLE(veh, FALSE))) veh = 0;
        }
        if (veh == c.unit) return;

        // класс машины спрашиваем только когда она сменилась
        c.unit = veh;
        c.kind = peds::Unit::None;
        if (!veh) return;
        const Hash model = ENTITY::GET_ENTITY_MODEL(veh);
        if (VEHICLE::IS_THIS_MODEL_A_CAR(model) || VEHICLE::IS_THIS_MODEL_A_BIKE(model)
            || VEHICLE::IS_THIS_MODEL_A_QUADBIKE(model)) c.kind = peds::Unit::Ground;
        else if (VEHICLE::IS_THIS_MODEL_A_HELI(model) || VEHICLE::IS_THIS_MODEL_A_PLANE(model)) c.kind = peds::Unit::Air;
        else if (VEHICLE::IS_THIS_MODEL_A_BOAT(model)) c.kind = peds::Unit::Boat;
    }
}

namespace peds
{
    const std::vector<Info>& All()
    {
        Snapshot();
        return s_list;
    }

    std::vector<Cop>& Cops()
    {
        const int now = cache::Now();
        if (now - s_lastAsk > IDLE_MS) for (Cop& c : s_cops) c.updatedAt = 0;
        s_lastAsk = now;
        Snapshot();
        return s_cops;
    }

    bool CopsReady()
    {
        for (const Cop& c : s_cops) if (!c.updatedAt) return false;
        return true;
    }

    const Cop* FindCop(Ped ped)
    {
        for (const Cop& c : s_cops) if (c.ped == ped) return &c;
        return nullptr;
    }

    void Update()
    {
        const int now = cache::Now();
        if (s_cops.empty() || now - s_lastAsk > IDLE_MS) return;

        const Vector3 playerPos = cache::PlayerPos();
        const float lodDistSq = static_cast<float>(cfg::o.timing.copLodDist * cfg::o.timing.copLodDist);

        int budget = cfg::o.timing.copsPerFrame;
        for (size_t i = 0; i < s_cops.size() && budget > 0; ++i)
        {
            Cop& c = s_cops[s_cursor++ % s_cops.size()];

            if (c.updatedAt && now >= c.updatedAt)
            {
                const float dx = c.pos.x - playerPos.x;
                const float dy = c.pos.y - playerPos.y;
                const int maxAge = (dx * dx + dy * dy <= lodDistSq)
                    ? cfg::o.timing.copStateMs
                    : cfg::o.timing.copFarStateMs;

                if (now - c.updatedAt < maxAge) continue;
            }

            Refresh(c);
            --budget;
        }
    }
}
