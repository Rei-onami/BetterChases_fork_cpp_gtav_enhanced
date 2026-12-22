#include "../data/tactics.h"
#include "../data/cache.h"
#include "../data/chase.h"
#include "../data/config.h"
#include "../data/input.h"
#include "../data/peds.h"
#include "../data/wanted.h"
#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace
{
    constexpr Hash WEAPON_STUNGUN = 0x3656C8C1; // 911657153

    struct CachedVeh
    {
        Vehicle veh = 0;
        Vector3 pos{};
    };

    Every s_copScanTimer;
    Every s_drivingTimer;
    Every s_populatedTimer;
    Every s_surrenderTimer;
    Every s_taserTimer;

    std::unordered_set<Ped> s_modifiedCops;
    std::vector<CachedVeh>  s_nearbyVehicles;

    bool s_populatedCached = false;
    bool s_isGettingBusted = false;
    bool s_handsUp = false;
    int  s_bustStars = 0;

    float DistSq(const Vector3& a, const Vector3& b)
    {
        const float dx = a.x - b.x;
        const float dy = a.y - b.y;
        const float dz = a.z - b.z;
        return dx * dx + dy * dy + dz * dz;
    }

    Vector3 LocalOffset(Entity entity, const Vector3& targetPos)
    {
        return ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(entity, targetPos.x, targetPos.y, targetPos.z);
    }

    void UpdatePopulatedCache(const Vector3& playerPos, const Vector3& playerVel)
    {
        if (!s_populatedTimer.Due(cfg::o.timing.populatedMs)) return;

        const Vector3 center{
            playerPos.x + playerVel.x,
            playerPos.y + playerVel.y,
            playerPos.z + playerVel.z
        };
        constexpr float RANGE_SQ = 40.0f * 40.0f;
        int count = 0;

        for (const peds::Info& info : peds::All())
        {
            if (info.cop || !info.human) continue;
            if (DistSq(info.pos, center) > RANGE_SQ) continue;
            if (!ENTITY::DOES_ENTITY_EXIST(info.ped) || ENTITY::IS_ENTITY_DEAD(info.ped, FALSE)) continue;

            if (++count >= 8)
            {
                s_populatedCached = true;
                return;
            }
        }
        s_populatedCached = false;
    }

    void RestoreCopWeapons()
    {
        if (s_modifiedCops.empty()) return;

        for (Ped cop : s_modifiedCops)
        {
            if (!ENTITY::DOES_ENTITY_EXIST(cop) || ENTITY::IS_ENTITY_DEAD(cop, FALSE)) continue;
            PED::SET_PED_CAN_SWITCH_WEAPON(cop, TRUE);
            if (WEAPON::GET_SELECTED_PED_WEAPON(cop) == WEAPON_STUNGUN)
            {
                const Hash best = WEAPON::GET_BEST_PED_WEAPON(cop, FALSE);
                if (best && best != WEAPON_STUNGUN)
                    WEAPON::SET_CURRENT_PED_WEAPON(cop, best, TRUE);
            }
        }
        s_modifiedCops.clear();
    }

    // Оптимизировано: нативы оружия и боя вызываются только раз в copScanMs,
    // а каждый кадр — только один ResetFlag для уже отобранных копов.
    void UpdateNonLethalWeapons(Ped playerPed, bool chaseActive, bool lethalAllowed)
    {
        if (!cfg::o.chase.requireLethal || !chaseActive || lethalAllowed)
        {
            RestoreCopWeapons();
            return;
        }

        const Vector3 playerPos = cache::PlayerPos();
        constexpr float TASER_RANGE_SQ = 60.0f * 60.0f;

        // Раз в copScanMs переводим ближних копов (и всех в бою) на тайзер
        if (s_copScanTimer.Due(cfg::o.timing.copScanMs))
        {
            for (auto it = s_modifiedCops.begin(); it != s_modifiedCops.end(); )
            {
                if (!ENTITY::DOES_ENTITY_EXIST(*it) || ENTITY::IS_ENTITY_DEAD(*it, FALSE))
                    it = s_modifiedCops.erase(it);
                else
                    ++it;
            }
            
            //выдавать тайзер ТОЛЬКО пешим копам(когда они вышли из машины)
            for (const peds::Cop& c : peds::Cops())
            {
                if (!c.updatedAt || !c.alive) continue;
                if (s_modifiedCops.count(c.ped)) continue;

                // Не выдаём тайзер копам внутри машины — иначе они не выходят из авто!
                if (PED::IS_PED_IN_ANY_VEHICLE(c.ped, FALSE)) continue;

                const bool nearPlayer = DistSq(c.pos, playerPos) <= TASER_RANGE_SQ;
                if (nearPlayer || PED::IS_PED_IN_COMBAT(c.ped, playerPed))
                {
                    WEAPON::GIVE_WEAPON_TO_PED(c.ped, WEAPON_STUNGUN, 100, FALSE, TRUE);
                    WEAPON::SET_CURRENT_PED_WEAPON(c.ped, WEAPON_STUNGUN, TRUE);
                    PED::SET_PED_CAN_SWITCH_WEAPON(c.ped, FALSE);
                    WEAPON::SET_PED_INFINITE_AMMO(c.ped, TRUE, WEAPON_STUNGUN);
                    s_modifiedCops.insert(c.ped);
                }
            }
        }

        if (s_modifiedCops.empty()) return;

        // Раз в TaserMs следим, чтобы игра не переключила копа обратно на пистолет/дубинку
        if (s_taserTimer.Due(cfg::o.timing.taserMs))
        {
            for (Ped cop : s_modifiedCops)
            {
                if (WEAPON::GET_SELECTED_PED_WEAPON(cop) != WEAPON_STUNGUN)
                {
                    WEAPON::GIVE_WEAPON_TO_PED(cop, WEAPON_STUNGUN, 100, FALSE, TRUE);
                    WEAPON::SET_CURRENT_PED_WEAPON(cop, WEAPON_STUNGUN, TRUE);
                }
            }
        }

        const bool playerProtected =
            cache::PlayerVehicle() != 0 ||
            PED::IS_PED_BEING_STUNNED(playerPed, 0) != 0 ||
            PED::IS_PED_RAGDOLL(playerPed) != 0 ||
            PED::IS_PED_PRONE(playerPed) != 0;

        if (playerProtected)
        {
            // Блокируем выстрел только когда игрок в машине, уже оглушён или лежит
            for (Ped cop : s_modifiedCops)
                PED::SET_PED_RESET_FLAG(cop, 128, TRUE);
        }
    }


    // Оптимизировано: координаты машин кэшируются при сканировании, а физика торможения
    // работает с шагом ~35 мс вместо 144 раз в секунду.
    void UpdateDrivingTactics(Ped playerPed, Vehicle playerVeh, bool chaseActive, bool pitAllowed)
    {
        const bool checkPit = cfg::o.chase.requirePit && chaseActive && playerVeh != 0;
        const bool checkTraffic = cfg::o.chase.copsManageTraffic && chaseActive;
        if (!checkPit && !checkTraffic) return;

        const bool scanDue = checkTraffic && s_copScanTimer.Due(cfg::o.timing.copScanMs);
        const bool driveDue = s_drivingTimer.Due(cfg::o.timing.drivingTacticsMs);
        if (!scanDue && !driveDue) return;

        const Vector3 playerPos = cache::PlayerPos();

        // Обновляем кэш машин вокруг игрока раз в copScanMs (150 мс)
        if (scanDue)
        {
            s_nearbyVehicles.clear();
            int handles[256];
            const int count = worldGetAllVehicles(handles, 256);
            constexpr float SCAN_RADIUS_SQ = 120.0f * 120.0f;

            for (int i = 0; i < count; ++i)
            {
                const Vehicle v = handles[i];
                if (v == playerVeh || !ENTITY::DOES_ENTITY_EXIST(v)) continue;
                const Vector3 vPos = ENTITY::GET_ENTITY_COORDS(v, FALSE);
                if (DistSq(vPos, playerPos) <= SCAN_RADIUS_SQ)
                    s_nearbyVehicles.push_back({ v, vPos });
            }
        }

        if (!driveDue) return;

        // Физическое притормаживание проверяем раз в DrivingTacticsMs (по умолчанию 35 мс)
        if (!s_drivingTimer.Due(cfg::o.timing.drivingTacticsMs)) return;

        const Vector3 playerVel = ENTITY::GET_ENTITY_VELOCITY(playerPed);
        if (checkPit)
            UpdatePopulatedCache(playerPos, playerVel);

        const Vector3 playerVehPos = playerVeh ? ENTITY::GET_ENTITY_COORDS(playerVeh, FALSE) : Vector3{};
        const float playerVehSpeed = playerVeh ? ENTITY::GET_ENTITY_SPEED(playerVeh) : 0.0f;
        const bool playerVehMovingFwd = playerVeh && ENTITY::GET_ENTITY_SPEED_VECTOR(playerVeh, TRUE).y > 0.0f;
        const bool forbidPitNow = checkPit && (!pitAllowed || s_populatedCached);

        static std::vector<Vehicle> processedVehs;
        processedVehs.clear();

        for (const peds::Cop& c : peds::Cops())
        {
            if (!c.updatedAt || !c.alive || !c.unit) continue;
            if (c.kind != peds::Unit::Ground && c.kind != peds::Unit::Boat) continue;

            const Vehicle copVeh = c.unit;
            if (std::find(processedVehs.begin(), processedVehs.end(), copVeh) != processedVehs.end()) continue;
            processedVehs.push_back(copVeh);

            if (!ENTITY::DOES_ENTITY_EXIST(copVeh) || !VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(copVeh)) continue;

            const Vector3 copVehPos = ENTITY::GET_ENTITY_COORDS(copVeh, FALSE);
            const float copFwdSpeed = ENTITY::GET_ENTITY_SPEED_VECTOR(copVeh, TRUE).y;
            if (copFwdSpeed <= 0.0f) continue;

            const float copSpeed = ENTITY::GET_ENTITY_SPEED(copVeh);

            // 1. Запрет тарана (PIT) игрока
            if (forbidPitNow && playerVehMovingFwd && DistSq(copVehPos, playerVehPos) <= 14.0f * 14.0f)
            {
                const Vector3 off = LocalOffset(copVeh, playerVehPos);
                const float diff = copSpeed - playerVehSpeed;
                if (diff > 0.0f && off.y > 0.0f && off.y < 14.0f && std::fabs(off.x) < 2.0f && std::fabs(off.z) < 3.0f)
                {
                    const float brake = diff < 0.6f ? -diff : -0.6f;
                    ENTITY::APPLY_FORCE_TO_ENTITY(copVeh, 1, 0.0f, brake, 0.0f, 0.0f, 0.0f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
                    continue;
                }
            }

            // 2. Контроль трафика (если скорость > 5 м/с)
            if (!checkTraffic || copFwdSpeed <= 5.0f) continue;

            bool braked = false;

            for (const peds::Info& info : peds::All())
            {
                if (DistSq(copVehPos, info.pos) > 15.0f * 15.0f) continue;
                if (!ENTITY::DOES_ENTITY_EXIST(info.ped) || PED::IS_PED_IN_ANY_VEHICLE(info.ped, FALSE)) continue;

                const Vector3 pedPos = ENTITY::GET_ENTITY_COORDS(info.ped, FALSE);
                const Vector3 off = LocalOffset(copVeh, pedPos);
                if (off.y > 0.0f && off.y < 14.0f && std::fabs(off.x) < 2.0f && std::fabs(off.z) < 3.0f)
                {
                    const float pedFwd = ENTITY::GET_ENTITY_SPEED_VECTOR(info.ped, TRUE).y;
                    const float diff = copSpeed - pedFwd;
                    if (diff > 0.0f)
                    {
                        const float brake = diff < 0.8f ? -diff : -0.8f;
                        ENTITY::APPLY_FORCE_TO_ENTITY(copVeh, 1, 0.0f, brake, 0.0f, 0.0f, 0.0f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
                        braked = true;
                        break;
                    }
                }
            }

            if (braked) continue;

            for (const CachedVeh& other : s_nearbyVehicles)
            {
                if (other.veh == copVeh) continue;
                // Отсев по кэшированным координатам (0 нативов!)
                if (DistSq(copVehPos, other.pos) > 16.0f * 16.0f) continue;
                if (!ENTITY::DOES_ENTITY_EXIST(other.veh)) continue;
                const Vector3 freshPos = ENTITY::GET_ENTITY_COORDS(other.veh, FALSE);
                const Vector3 off = LocalOffset(copVeh, freshPos);
                if (off.y > 0.0f && off.y < 14.0f && std::fabs(off.x) < 2.0f && std::fabs(off.z) < 3.0f)
                {
                    const float otherFwd = ENTITY::GET_ENTITY_SPEED_VECTOR(other.veh, TRUE).y;
                    const float diff = copSpeed - otherFwd;
                    if (diff > 0.0f)
                    {
                        const float brake = diff < 0.8f ? -diff : -0.8f;
                        ENTITY::APPLY_FORCE_TO_ENTITY(copVeh, 1, 0.0f, brake, 0.0f, 0.0f, 0.0f, 0.0f, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
                        break;
                    }
                }
            }
        }
}
void UpdateSurrender(Ped playerPed, bool chaseActive)
{
    if (!s_surrenderTimer.Due(cfg::o.timing.surrenderMs)) return;
    if (!cfg::o.chase.allowBust || !chaseActive || wanted::Level() >= 5)
    {
        if (s_isGettingBusted || s_handsUp) tactics::Reset();
        return;
    }
    const bool canSurrenderState =
        cache::PlayerVehicle() == 0 &&
        !PED::IS_PED_SWIMMING(playerPed) &&
        !PED::IS_PED_SWIMMING_UNDER_WATER(playerPed) &&
        !PED::IS_PED_FALLING(playerPed) &&
        !PED::IS_PED_JUMPING(playerPed) &&
        !PED::IS_PED_IN_COVER(playerPed, FALSE) &&
        !PLAYER::IS_PLAYER_FREE_AIMING(cache::PlayerId()) &&
        ENTITY::GET_ENTITY_SPEED(playerPed) < 2.0f;
    bool buttonHeld = false;
    if (canSurrenderState)
    {
        const bool keyDown = cfg::o.surrenderKey != 0 && input::Held(cfg::o.surrenderKey);
        const bool padDown = cfg::o.surrenderButton != 0 && PAD::IS_CONTROL_PRESSED(0, cfg::o.surrenderButton) != 0;
        buttonHeld = keyDown || padDown;
    }
    bool copNearby = false;
    if (buttonHeld)
    {
        const Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, FALSE);
        constexpr float BUST_RADIUS_SQ = 20.0f * 20.0f;
        for (const peds::Cop& c : peds::Cops())
        {
            if (c.updatedAt && c.alive && DistSq(c.pos, pPos) <= BUST_RADIUS_SQ)
            {
                copNearby = true;
                break;
            }
        }
    }
    s_isGettingBusted = buttonHeld && copNearby;
    chase::SetBusting(s_isGettingBusted);
    const int currentStars = cache::Wanted();
    if (s_isGettingBusted && currentStars > 1)
    {
        s_bustStars = currentStars;
        wanted::Set(1);
        wanted::SetMax(1);
    }
    else if (!s_isGettingBusted && s_bustStars > 1)
    {
        wanted::SetMax(5);
        wanted::Set(s_bustStars);
        s_bustStars = 0;
    }
    const bool incapacitated =
        PED::IS_PED_BEING_STUNNED(playerPed, 0) != 0 ||
        PED::IS_PED_RAGDOLL(playerPed) != 0 ||
        PED::IS_PED_PRONE(playerPed) != 0;
    if (s_isGettingBusted && !incapacitated)
    {
        if (!s_handsUp)
        {
            STREAMING::REQUEST_ANIM_DICT("mp_am_hold_up");
            if (STREAMING::HAS_ANIM_DICT_LOADED("mp_am_hold_up"))
            {
                TASK::TASK_PLAY_ANIM(playerPed, "mp_am_hold_up", "handsup_base", 2.0f, 1.0f, -1, 1, 0.0f, FALSE, FALSE, FALSE);
                s_handsUp = true;
            }
        }
    }
    else if (s_handsUp)
    {
        TASK::STOP_ANIM_TASK(playerPed, "mp_am_hold_up", "handsup_base", 1.0f);
        s_handsUp = false;
    }
}
}
namespace tactics
{
    void Reset()
    {
        RestoreCopWeapons();
        s_isGettingBusted = false;
        chase::SetBusting(false);
        if (s_bustStars > 1)
        {
            wanted::SetMax(5);
            s_bustStars = 0;
        }
        if (s_handsUp)
        {
            TASK::STOP_ANIM_TASK(cache::PlayerPed(), "mp_am_hold_up", "handsup_base", 1.0f);
            s_handsUp = false;
        }
    }
    void Update()
    {
        if (!cfg::o.chase.enabled)
        {
            Reset();
            return;
        }
        const bool chaseActive = chase::Active();
        if (!chaseActive)
        {
            if (!s_modifiedCops.empty() || s_isGettingBusted || s_handsUp)
                Reset();
            return;
        }
        const Ped playerPed = cache::PlayerPed();
        const Vehicle playerVeh = cache::PlayerVehicle();
        const chase::Record& rec = chase::Current();
        UpdateNonLethalWeapons(playerPed, chaseActive, rec.lethal);
        UpdateDrivingTactics(playerPed, playerVeh, chaseActive, rec.pit);
        UpdateSurrender(playerPed, chaseActive);
    }
}