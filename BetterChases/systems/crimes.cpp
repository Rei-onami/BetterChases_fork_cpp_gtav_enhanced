#define NOMINMAX
#include "../data/crimes.h"
#include "../data/cache.h"
#include "../data/chase.h"
#include "../data/notify.h"
#include "../data/peds.h"
#include "../data/witnesses.h"
#include <algorithm>
#include <cstdio>
#include <unordered_set>

namespace
{
    constexpr float MAX_CRIME_DIST_SQ = 75.0f * 75.0f; // дальше 75м урон в ближнем бою/ДТП не проверяем

    bool s_shot = false;
    std::unordered_set<Ped> s_counted;
    size_t s_cursor = 0;

    struct Words { const char* title; const char* text; const char* hint; };

    const Words WORDS[cfg::CRIME_COUNT] = {
        { "Grand Theft Auto",   "Suspect is stealing a vehicle",       "You were spotted stealing a vehicle during a chase." },
        { "Stolen Vehicle",     "Suspect is driving a stolen vehicle", "You were spotted driving a stolen vehicle during a chase." },
        { "Excessive Speeding", "",                                    "You were spotted driving very fast during a chase." },
        { "Reckless Driving",   "Suspect is driving recklessly",       "You have been driving on sidewalks or the wrong way." },
        { "Armed Suspect",      "Suspect is armed with a weapon",      "You were spotted brandishing a weapon during a chase." },
        { "Raised Weapon",      "Suspect is aiming a weapon",          "You were spotted aiming a weapon during a chase." },
        { "Assault",            "Suspect assaulted a civilian",        "You were spotted harming a civilian during a chase." },
        { "Assaulting Police",  "Suspect assaulted a police officer",  "You were spotted harming a police officer during a chase." },
        { "Shots fired",        "Shots have been fired",               "You were spotted shooting a weapon during a chase." },
        { "Murder",             "Suspect killed a civilian",           "You were spotted killing a civilian during a chase." },
        { "Police Murder",      "Suspect killed a police officer",     "You were spotted killing a police officer during a chase." },
    };

    bool Pending(int id)
    {
        return cfg::o.crime[id].enabled && !chase::Current().crime[id];
    }

    bool Eligible(int id, const Report& r)
    {
        if (!Pending(id)) return false;
        const cfg::Crime& c = cfg::o.crime[id];
        if (c.maxWantedLevel != 0 && r.wanted > c.maxWantedLevel) return false;
        return c.witnessThreshold == 0 || witnesses::MaxRecognition() >= c.witnessThreshold;
    }

    void Commit(int id, Report& r, const char* text = nullptr)
    {
        const cfg::Crime& c = cfg::o.crime[id];
        if (!chase::Raise(r, c.wantedLevel, c.pit, c.lethal, c.backup)) return;
        chase::Current().crime[id] = true;
        r.title = WORDS[id].title;
        r.text = text ? text : WORDS[id].text;
        if (cfg::o.displayHints) notify::Hint(WORDS[id].hint);
    }

    bool IsArmed(Ped ped)
    {
        static const Hash NOT_WEAPONS[] = {
            0xA2719263, 0xF9E6AA4B, 0x23C9F95C, 0x84BD7BFD, 0x060EC506, 0x7F7497E5, 0x497FACC3,
            0x47757124, 0x8BB05FD7, 0x440E4788, 0x4E875F73, 0xD8DF3C3C, 0x678B81B1, 0xA720365C,
            0xFBAB5776, 0x34A67B97, 0x94117305, 0xFDBC8A50, 0x0787F0BB, 0x19044EE0 };
        const Hash weapon = WEAPON::GET_SELECTED_PED_WEAPON(ped);
        for (const Hash h : NOT_WEAPONS) if (h == weapon) return false;
        return WEAPON::IS_PED_ARMED(ped, 7) != 0;
    }

    void Speeding(Report& r)
    {
        const Vehicle veh = cache::PlayerVehicle();
        if (!veh) return;
        const float speed = ENTITY::GET_ENTITY_SPEED(veh);
        if (speed <= cfg::o.crime[cfg::SPEEDING].speed) return;

        const bool metric = MISC::SHOULD_USE_METRIC_MEASUREMENTS() != 0;
        char text[96];
        snprintf(text, sizeof(text), "Suspect is speeding excessively at over ~y~%.0f%s~w~",
                 speed * (metric ? 3.6f : 2.237f), metric ? "KPH" : "MPH");
        Commit(cfg::SPEEDING, r, text);
    }

    void Reckless(Report& r)
    {
        const Vehicle veh = cache::PlayerVehicle();
        if (!veh || ENTITY::GET_ENTITY_SPEED(veh) <= cfg::o.crime[cfg::RECKLESS].speed) return;
        if (VEHICLE::IS_THIS_MODEL_A_BICYCLE(ENTITY::GET_ENTITY_MODEL(veh))) return;

        const auto recent = [](int ms) { return ms > -1 && ms < 1000; };
        const Player player = cache::PlayerId();
        if (recent(PLAYER::GET_TIME_SINCE_PLAYER_DROVE_AGAINST_TRAFFIC(player))
            || recent(PLAYER::GET_TIME_SINCE_PLAYER_DROVE_ON_PAVEMENT(player)))
            Commit(cfg::RECKLESS, r);
    }

    struct Hits { bool assault = false, police = false, murder = false, policeMurder = false; };

    // Отбираем только ближних педов по кэшированным координатам (0 нативов на фильтрацию)
    Hits ScanPeds(const Report& r)
    {
        Hits hits;
        const bool assault = Eligible(cfg::ASSAULT, r);
        const bool police = Eligible(cfg::POLICE_ASSAULT, r);
        const bool murder = Pending(cfg::MURDER);
        const bool policeMurder = Pending(cfg::POLICE_MURDER);
        if (!assault && !police && !murder && !policeMurder) return hits;

        const auto& list = peds::All();
        if (list.empty()) return hits;

        const Ped player = cache::PlayerPed();
        const Vehicle veh = cache::PlayerVehicle();
        const Vector3 pPos = ENTITY::GET_ENTITY_COORDS(player, FALSE);

        static std::vector<peds::Info> nearby;
        nearby.clear();
        for (const peds::Info& info : list)
        {
            if (!info.human) continue;
            const bool wantHit = info.cop ? police : assault;
            const bool wantKill = info.cop ? policeMurder : murder;
            if (!wantHit && !wantKill) continue;

            const float dx = info.pos.x - pPos.x;
            const float dy = info.pos.y - pPos.y;
            if (dx * dx + dy * dy <= MAX_CRIME_DIST_SQ)
                nearby.push_back(info);
        }

        if (nearby.empty()) return hits;

        const size_t n = std::min(static_cast<size_t>(cfg::o.timing.crimePedsPerTick), nearby.size());
        for (size_t i = 0; i < n; ++i)
        {
            const peds::Info& info = nearby[s_cursor++ % nearby.size()];
            const bool wantHit = info.cop ? police && !hits.police : assault && !hits.assault;
            const bool wantKill = info.cop ? policeMurder : murder;
            if (!wantHit && !wantKill) continue;
            if (!ENTITY::DOES_ENTITY_EXIST(info.ped)) continue;

            if (wantHit && (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(info.ped, player, TRUE)
                            || (veh && ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(info.ped, veh, TRUE))))
                (info.cop ? hits.police : hits.assault) = true;

            if (!wantKill || !ENTITY::IS_ENTITY_DEAD(info.ped, FALSE) || s_counted.count(info.ped)) continue;
            const Entity killer = PED::GET_PED_SOURCE_OF_DEATH(info.ped);
            if (!killer || (killer != player && killer != veh)) continue;
            s_counted.insert(info.ped);
            const int id = info.cop ? cfg::POLICE_MURDER : cfg::MURDER;
            if (Eligible(id, r)) (info.cop ? hits.policeMurder : hits.murder) = true;
        }
        return hits;
    }
}

namespace crimes
{
    void Reset()
    {
        s_shot = false;
        s_counted.clear();
    }

    void Frame()
    {
        if (!s_shot && Pending(cfg::SHOOTING)) s_shot = PED::IS_PED_SHOOTING(cache::PlayerPed()) != 0;
    }

    void Check(Report& r)
    {
        const Ped ped = cache::PlayerPed();
        const chase::Record& rec = chase::Current();

        if (!rec.crime[cfg::GTA] && Eligible(cfg::STOLEN, r))
        {
            const Vehicle veh = cache::PlayerVehicle();
            if (veh && VEHICLE::IS_VEHICLE_STOLEN(veh)) Commit(cfg::STOLEN, r);
        }
        if (Eligible(cfg::GTA, r)
            && (PED::IS_PED_JACKING(ped) || PED::IS_PED_TRYING_TO_ENTER_A_LOCKED_VEHICLE(ped)))
            Commit(cfg::GTA, r);
        if (Eligible(cfg::SPEEDING, r)) Speeding(r);
        if (Eligible(cfg::RECKLESS, r)) Reckless(r);

        int armed = -1;
        const auto Armed = [&armed, ped] { if (armed < 0) armed = IsArmed(ped); return armed == 1; };

        if (Eligible(cfg::ARMED, r) && Armed() && !PED::IS_PED_SITTING_IN_ANY_VEHICLE(ped))
            Commit(cfg::ARMED, r);
        if (Eligible(cfg::AIMING, r) && Armed() && PED::GET_PED_CONFIG_FLAG(ped, 78, TRUE))
            Commit(cfg::AIMING, r);

        const Hits hits = ScanPeds(r);
        if (hits.assault && Eligible(cfg::ASSAULT, r)) Commit(cfg::ASSAULT, r);
        if (hits.police && Eligible(cfg::POLICE_ASSAULT, r)) Commit(cfg::POLICE_ASSAULT, r);
        if (s_shot && Eligible(cfg::SHOOTING, r) && Armed()) Commit(cfg::SHOOTING, r);
        if (hits.murder && Eligible(cfg::MURDER, r)) Commit(cfg::MURDER, r);
        if (hits.policeMurder && Eligible(cfg::POLICE_MURDER, r)) Commit(cfg::POLICE_MURDER, r);
        s_shot = false;
    }
}