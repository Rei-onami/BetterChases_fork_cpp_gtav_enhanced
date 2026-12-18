#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "../data/witnesses.h"
#include "../data/peds.h"
#include "../data/cache.h"
#include "../data/config.h"
#include "../data/ui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace
{
    constexpr size_t MAX_COPS = 6;
    constexpr float  MAX_DISTANCE = 60.0f;
    constexpr float  VIEW_ANGLE = 60.0f;
    constexpr float  DEG_TO_RAD = 0.0174532925f;
    constexpr Hash   RHINO = 0x2EA68690;

    constexpr int MAX_FACING = 4;      // проверок "смотрит ли" за один такт поиска
    constexpr int MAX_MISSES = 2;      // промахов (морганий) подряд до потери ведущего

    std::vector<witnesses::Witness> s_cops;
    Every  s_accTimer;                 // таймер накопления/остывания шкалы
    Every  s_trackTimer;               // таймер "моргания" луча ведущего копа
    Every  s_searchTimer;              // таймер луча в режиме поиска (игрок спрятался)
    Every  s_challengeTimer;           // редкая проверка, не подошёл ли другой коп ближе

    Ped    s_lead = 0;
    int    s_misses = 0;
    int    s_lastAccMs = 0;
    size_t s_cursor = 0;
    bool   s_warrantSearch = false;
    float  s_pedMatch = 0.0f, s_vehicleMatch = 0.0f;

    template <typename T>
    auto probeCall(int, T x1, T y1, T z1, T x2, T y2, T z2)
        -> decltype(SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(x1, y1, z1, x2, y2, z2, -1, 0, 7))
    {
        return SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(x1, y1, z1, x2, y2, z2, -1, 0, 7);
    }

    template <typename T>
    auto probeCall(long, T x1, T y1, T z1, T x2, T y2, T z2)
        -> decltype(SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE({ x1, y1, z1 }, { x2, y2, z2 }, -1, 0, 7))
    {
        return SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE({ x1, y1, z1 }, { x2, y2, z2 }, -1, 0, 7);
    }

    float Length(const Vector3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

    float Distance(const Vector3& a, const Vector3& b)
    {
        const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
        return std::sqrt(x * x + y * y + z * z);
    }

    // Дешёвая математическая проверка угла обзора по кэшированному heading (0 нативов!)
    bool FacingCached(const peds::Cop& cop, const Vector3& targetPos)
    {
        const float dx = targetPos.x - cop.pos.x;
        const float dy = targetPos.y - cop.pos.y;
        const float distSq = dx * dx + dy * dy;
        if (distSq < 1.0f) return true; // вплотную

        // В GTA V heading 0 = север (+Y), 90 = запад (-X)
        const float rad = cop.heading * DEG_TO_RAD;
        const float fwdX = -std::sin(rad);
        const float fwdY = std::cos(rad);
        const float dot = (dx * fwdX + dy * fwdY) / std::sqrt(distSq);
        // VIEW_ANGLE = 60 град в каждую сторону (итого сектор 120 град, cos(60) = 0.5)
        return dot >= 0.45f; // небольшой запас на задержку кэша heading
    }

    bool CanBeIdentified(Vehicle veh)
    {
        if (!veh) return true;
        const Hash model = ENTITY::GET_ENTITY_MODEL(veh);
        if (model == RHINO) return false;
        if (VEHICLE::IS_THIS_MODEL_A_BIKE(model) || VEHICLE::IS_THIS_MODEL_A_BICYCLE(model)
            || VEHICLE::IS_THIS_MODEL_A_QUADBIKE(model)) return true;
        if (VEHICLE::DOES_VEHICLE_HAVE_ROOF(veh) && VEHICLE::GET_CONVERTIBLE_ROOF_STATE(veh) == 2) return true;
        if (VEHICLE::ARE_ALL_VEHICLE_WINDOWS_INTACT(veh))
        {
            const int tint = VEHICLE::GET_VEHICLE_WINDOW_TINT(veh);
            if (tint != 0 && tint != 4 && tint != -1) return false;
        }
        return !PAD::IS_CONTROL_PRESSED(0, 73);
    }

    struct PlayerView
    {
        bool    ready = false, placed = false;
        Ped     ped = 0;
        Vehicle vehicle = 0;
        Vector3 pos{};
        float   speed = 0.0f;
        bool    identifiable = true;

        void Place()
        {
            if (placed) return;
            placed = true;
            ped = cache::PlayerPed();
            pos = ENTITY::GET_ENTITY_COORDS(ped, FALSE);
        }

        void Need()
        {
            Place();
            if (ready) return;
            ready = true;
            vehicle = cache::PlayerVehicle();
            speed = Length(ENTITY::GET_ENTITY_VELOCITY(ped));
            identifiable = CanBeIdentified(vehicle);
        }
    };

    bool Alive(Ped ped)
    {
        return ENTITY::DOES_ENTITY_EXIST(ped) && !ENTITY::IS_ENTITY_DEAD(ped, FALSE);
    }

    bool Ray(Ped cop, PlayerView& p)
    {
        p.Need();
        Vector3 from;
        if (PED::IS_PED_IN_ANY_VEHICLE(cop, FALSE))
        {
            const Vehicle veh = PED::GET_VEHICLE_PED_IS_IN(cop, FALSE);
            from = ENTITY::GET_ENTITY_COORDS(veh, FALSE);
            from.z += VEHICLE::IS_THIS_MODEL_A_HELI(ENTITY::GET_ENTITY_MODEL(veh)) ? -10.0f : 11.0f;
        }
        else
        {
            from = ENTITY::GET_ENTITY_COORDS(cop, FALSE);
            from.z += 5.0f;
        }

        const int probe = probeCall(0, from.x, from.y, from.z, p.pos.x, p.pos.y, p.pos.z);
        BOOL hit = FALSE;
        Vector3 end{}, normal{};
        Entity entity = 0;
        SHAPETEST::GET_SHAPE_TEST_RESULT(probe, &hit, &end, &normal, &entity);
        return hit && entity && (entity == p.ped || entity == p.vehicle);
    }

    double Falloff(double value, double near_, double limit, double shift, double span)
    {
        if (value <= near_) return 100.0;
        if (value >= limit) return 0.0;
        return std::round(std::fabs(((value - shift) / span - 1.0) * 100.0));
    }

    void Recognize(witnesses::Witness& w, const PlayerView& p)
    {
        const double dist = Distance(p.pos, ENTITY::GET_ENTITY_COORDS(w.ped, FALSE));
        const double diff = std::round(std::fabs(p.speed - Length(ENTITY::GET_ENTITY_VELOCITY(w.ped))));
        w.distance = static_cast<float>(dist);
        w.recognition = w.vehicleRecognition = 0.0;
        w.lastKnown = p.pos;
        w.hasLastKnown = true;

        if (p.vehicle)
        {
            w.vehicleRecognition = std::min(
                Falloff(dist, MAX_DISTANCE / 6, MAX_DISTANCE, 30, MAX_DISTANCE - MAX_DISTANCE / 6),
                Falloff(diff, 8, 50, 8, 42));
            if (p.identifiable || dist <= 3)
                w.recognition = std::min(Falloff(dist, 8, 30, 8, 22), Falloff(diff, 4, 15, 4, 11));
        }
        else if (p.identifiable)
        {
            w.recognition = std::min(Falloff(dist, 15, 60, 15, 45), Falloff(diff, 4, 15, 4, 11));
        }
    }

    void Accumulate(double& spotted, double recognition, double rate)
    {
        if (recognition <= 25) spotted -= 1.0 * rate;
        else if (recognition < 50)  spotted -= 0.25 * rate;
        else if (recognition < 75) { if (spotted < 20) spotted += 0.25 * rate; }
        else if (recognition < 100) spotted += 0.5 * rate;
        else                        spotted += 5.0 * rate;
        spotted = spotted < 0 ? 0 : spotted > 100 ? 100 : spotted;
    }

    witnesses::Witness* Find(Ped ped)
    {
        for (auto& w : s_cops) if (w.ped == ped) return &w;
        return nullptr;
    }

    double Best(const witnesses::Witness& w) { return std::max(w.recognition, w.vehicleRecognition); }

    Ped NextFacing(PlayerView& p)
    {
        struct Candidate { float distance; Ped ped; };
        static std::vector<Candidate> found;
        found.clear();

        p.Place();
        for (const peds::Cop& c : peds::Cops())
        {
            if (!c.updatedAt || !c.alive || c.ped == s_lead) continue;
            const float d = Distance(p.pos, c.pos);
            // Фильтруем по кэшированной дистанции и углу поворота БЕЗ вызова нативов
            if (d <= MAX_DISTANCE && FacingCached(c, p.pos))
                found.push_back({ d, c.ped });
        }
        if (found.empty()) return 0;

        std::sort(found.begin(), found.end(),
            [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });

        const size_t tries = std::min(static_cast<size_t>(MAX_FACING), found.size());
        for (size_t i = 0; i < tries; ++i)
        {
            const Ped ped = found[s_cursor++ % found.size()].ped;
            if (Alive(ped) && PED::IS_PED_FACING_PED(ped, p.ped, VIEW_ANGLE)) return ped;
        }
        return 0;
    }

    void Promote(const witnesses::Witness& seen)
    {
        if (witnesses::Witness* old = Find(s_lead)) old->recognition = old->vehicleRecognition = 0.0;
        s_lead = seen.ped;
        s_misses = 0;

        if (witnesses::Witness* w = Find(seen.ped))
        {
            w->distance = seen.distance;
            w->recognition = seen.recognition;
            w->vehicleRecognition = seen.vehicleRecognition;
            w->lastKnown = seen.lastKnown;
            w->hasLastKnown = seen.hasLastKnown;
            return;
        }
        if (s_cops.size() >= MAX_COPS)
        {
            auto weakest = std::min_element(s_cops.begin(), s_cops.end(),
                [](const witnesses::Witness& a, const witnesses::Witness& b)
                { return std::max(a.spotted, a.vehicleSpotted) < std::max(b.spotted, b.vehicleSpotted); });
            s_cops.erase(weakest);
        }
        s_cops.push_back(seen);
    }

    // Режим поиска (игрок спрятался): лучи с интервалом witnessSearchMs (~350 мс)
    void Search(PlayerView& p)
    {
        const Ped ped = NextFacing(p);
        if (!ped || !Ray(ped, p)) return;
        witnesses::Witness w;
        if (const witnesses::Witness* known = Find(ped)) w = *known;
        w.ped = ped;
        Recognize(w, p);
        Promote(w);
    }

    // Ведущий коп "моргает" с интервалом witnessTrackMs (~500 мс)
    void CheckLead(PlayerView& p)
    {
        witnesses::Witness* w = Find(s_lead);
        if (!w || !Alive(s_lead)) { s_lead = 0; return; }

        p.Place();
        if (PED::IS_PED_FACING_PED(s_lead, p.ped, VIEW_ANGLE) && Ray(s_lead, p))
        {
            s_misses = 0;
            Recognize(*w, p);
        }
        else if (++s_misses >= MAX_MISSES)
        {
            // Промахнулись пару "морганий" подряд — сбрасываем текущее recognition,
            // но накопленное spotted остывает плавно по таймеру, а не мгновенно!
            w->recognition = w->vehicleRecognition = 0.0;
            s_lead = 0;
        }
    }
    void Challenge(PlayerView& p)
    {
        const witnesses::Witness* lead = Find(s_lead);
        if (!lead || lead->recognition >= 100) return;
        const double leadBest = Best(*lead);
        const Ped ped = NextFacing(p);
        if (!ped || !Ray(ped, p)) return;
        witnesses::Witness w;
        if (const witnesses::Witness* known = Find(ped)) w = *known;
        w.ped = ped;
        Recognize(w, p);
        if (Best(w) > leadBest) Promote(w);
    }
}
namespace witnesses
{
    std::vector<Witness>& Cops() { return s_cops; }
    void SetWarrantSearch(bool active, float pedMatch, float vehicleMatch)
    {
        s_warrantSearch = active;
        s_pedMatch = pedMatch;
        s_vehicleMatch = vehicleMatch;
    }
    double MaxRecognition(bool vehicle)
    {
        double best = 0.0;
        for (const Witness& w : s_cops) best = std::max(best, vehicle ? w.vehicleRecognition : w.recognition);
        return best;
    }
    void Update()
    {
        const bool chase = cfg::o.chase.enabled && cache::Wanted() > 0;
        if (!chase && !s_warrantSearch)
        {
            s_cops.clear();
            s_lead = 0;
            s_lastAccMs = 0;
            return;
        }
        peds::Cops(); // поддерживаем кэш копов в актуальном состоянии
        PlayerView player;
        // 1. Логика лучей с раздельным "морганием" для поиска и для ведения цели
        if (!s_lead)
        {
            if (s_searchTimer.Due(cfg::o.timing.witnessSearchMs))
                Search(player);
        }
        else
        {
            if (s_trackTimer.Due(cfg::o.timing.witnessTrackMs))
                CheckLead(player);
            else if (s_challengeTimer.Due(cfg::o.timing.witnessTrackMs * 3))
                Challenge(player);
        }
        // 2. Плавное накопление и остывание с учётом реально прошедшего времени (dt)
        const int accInterval = cfg::o.timing.witnessMs;
        if (!s_accTimer.Due(accInterval)) return;
        const int now = cache::Now();
        int dt = (s_lastAccMs > 0 && now > s_lastAccMs) ? (now - s_lastAccMs) : accInterval;
        if (dt > 2000) dt = accInterval; // защита от скачка времени после паузы/сейва
        s_lastAccMs = now;
        s_cops.erase(std::remove_if(s_cops.begin(), s_cops.end(), [](const Witness& w)
            {
                const peds::Cop* c = peds::FindCop(w.ped);
                return !c || (c->updatedAt && !c->alive);
            }), s_cops.end());
        // Эталон скорости: 1.0 за каждые 200 мс реального игрового времени
        double rate = static_cast<double>(dt) / 200.0;
        if (cfg::o.warrants.enabled) rate *= cfg::o.warrants.spotSpeed / 100.0;
        for (Witness& w : s_cops)
        {
            // Пока коп не "моргнул" (w.ped == s_lead), его текущее recognition сохраняется
            // и продолжает плавно накапливаться; когда цель потеряна (recognition == 0),
            // spotted плавно остывает с учётом dt.
            Accumulate(w.spotted, w.recognition, s_warrantSearch ? rate * s_pedMatch : rate);
            Accumulate(w.vehicleSpotted, w.vehicleRecognition, s_warrantSearch ? rate * s_vehicleMatch : rate);
        }
        s_cops.erase(std::remove_if(s_cops.begin(), s_cops.end(), [](const Witness& w)
            { return w.ped != s_lead && w.spotted <= 0.0 && w.vehicleSpotted <= 0.0; }), s_cops.end());
        if (s_lead && !Find(s_lead)) s_lead = 0;
    }
    void DrawDebug()
    {
        if (!cfg::o.debugWitnesses) return;
        const float x = 1000, y = 200;
        ui::Rect(x, y, 260, 28 + 20.0f * s_cops.size(), ui::BLACK);
        char line[96];
        snprintf(line, sizeof(line), "WITNESSES %d / %d", static_cast<int>(s_cops.size()), static_cast<int>(MAX_COPS));
        ui::Text(line, x + 8, y + 3, 0.30f, ui::GOLD);
        float row = y + 26;
        for (const Witness& w : s_cops)
        {
            snprintf(line, sizeof(line), "%s%.0fm  face %.0f/%.0f  car %.0f/%.0f",
                w.ped == s_lead ? "> " : "  ", w.distance, w.recognition, w.spotted, w.vehicleRecognition, w.vehicleSpotted);
            ui::Text(line, x + 8, row, 0.28f);
            row += 20;
        }
    }
}