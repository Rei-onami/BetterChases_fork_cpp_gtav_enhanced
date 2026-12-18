#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "../data/warrants.h"
#include "../data/cache.h"
#include "../data/config.h"
#include "../data/hud.h"
#include "../data/notify.h"
#include "../data/peds.h"
#include "../data/ui.h"
#include "../data/wanted.h"
#include "../data/witnesses.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
    constexpr int DESC_CHECK_MS = 10000;

    std::vector<warrants::Warrant> s_warrants;
    warrants::Warrant s_active;
    warrants::Warrant s_pedWarrant;
    warrants::Warrant s_vehWarrant;

    Every s_timer;
    Every s_descTimer;

    bool  s_wasWanted = false;
    Ped   s_lastChar = 0;
    float s_pedMatch = 0.0f;
    float s_vehMatch = 0.0f;

    struct Marker { Ped ped; ui::Color color; };
    std::vector<Marker> s_markers;

    long long GameMinutes()
    {
        int y = CLOCK::GET_CLOCK_YEAR();
        const int m = CLOCK::GET_CLOCK_MONTH() + 1;
        const int d = CLOCK::GET_CLOCK_DAY_OF_MONTH();
        y -= m <= 2;
        const int era = y / 400;
        const int yoe = y - era * 400;
        const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        const long long days = era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return days * 1440 + CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES();
    }

    const char* CharacterName(Hash hash)
    {
        switch (hash)
        {
        case 0x0D7114C9: return "Michael";
        case 0x9B22DBAF: return "Franklin";
        case 0x9B810FA2: return "Trevor";
        default:         return "Suspect";
        }
    }

    std::string VehicleName(Hash hash)
    {
        if (!hash) return "Vehicle";
        const char* display = VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL(hash);
        const char* label = display ? HUD::GET_FILENAME_FOR_AUDIO_CONVERSATION(display) : nullptr;
        return (label && label[0] && std::string(label) != "NULL") ? label : (display ? display : "Vehicle");
    }

    hud::VehicleKind GetVehicleKind(Hash hash)
    {
        if (!hash) return hud::VehicleKind::None;
        if (VEHICLE::IS_THIS_MODEL_A_BIKE(hash) || VEHICLE::IS_THIS_MODEL_A_BICYCLE(hash) || VEHICLE::IS_THIS_MODEL_A_QUADBIKE(hash))
            return hud::VehicleKind::Bike;
        if (VEHICLE::IS_THIS_MODEL_A_BOAT(hash))  return hud::VehicleKind::Boat;
        if (VEHICLE::IS_THIS_MODEL_A_PLANE(hash)) return hud::VehicleKind::Plane;
        if (VEHICLE::IS_THIS_MODEL_A_HELI(hash))  return hud::VehicleKind::Heli;
        return hud::VehicleKind::Car;
    }

    template <typename T>
    auto streetCall(int, T x, T y, T z, Hash* s, Hash* c) -> decltype(PATH::GET_STREET_NAME_AT_COORD(x, y, z, s, c))
    {
        PATH::GET_STREET_NAME_AT_COORD(x, y, z, s, c);
    }

    std::string StreetAt(const Vector3& pos)
    {
        Hash street = 0, cross = 0;
        PATH::GET_STREET_NAME_AT_COORD(pos.x, pos.y, pos.z, &street, &cross);
        const char* name = HUD::GET_STREET_NAME_FROM_HASH_KEY(street);
        return name ? name : "Los Santos";
    }

    long long ExpireMinutes(const warrants::Warrant& w)
    {
        int hours = 0;
        const int lvl = std::min(std::max(w.wantedLevel, 1), 5);
        for (int i = 0; i < lvl; ++i) hours += cfg::o.warrants.length[i];
        return w.issueMinutes + static_cast<long long>(hours) * 60LL;
    }

    std::string FormatExpire(const warrants::Warrant& w)
    {
        const long long rem = std::max(0LL, ExpireMinutes(w) - GameMinutes());
        const long long days = rem / 1440;
        const long long hours = (rem % 1440) / 60;
        const long long mins = rem % 60;

        std::string out;
        char buf[64];
        if (days > 0) { snprintf(buf, sizeof(buf), "%lld %s ", days, days == 1 ? "day" : "days"); out += buf; }
        if (hours > 0) { snprintf(buf, sizeof(buf), "%lld %s ", hours, hours == 1 ? "hour" : "hours"); out += buf; }
        if (mins > 0 || out.empty()) { snprintf(buf, sizeof(buf), "%lld %s", mins, mins == 1 ? "minute" : "minutes"); out += buf; }
        return out;
    }

    // Коэффициент свежести ордера: от 1.0 сразу после выдачи до (expirationMinMatch / 100) перед истечением
    float FreshnessMultiplier(const warrants::Warrant& w)
    {
        const float minMult = static_cast<float>((std::min)(100, (std::max)(0, cfg::o.warrants.expirationMinMatch))) / 100.0f;
        if (minMult >= 1.0f) return 1.0f; // 100% = остывание отключено

        const long long expireMin = ExpireMinutes(w);
        const long long totalMin = expireMin - w.issueMinutes;
        if (totalMin <= 0) return 1.0f;

        const long long remMin = (std::max)(0LL, expireMin - GameMinutes());
        const float ratio = (std::min)(1.0f, (std::max)(0.0f, static_cast<float>(remMin) / static_cast<float>(totalMin)));
        return minMult + (1.0f - minMult) * ratio;
    }

    bool IsMaskedOrHelmet(Ped ped)
    {
        if (PED::IS_PED_WEARING_HELMET(ped)) return true;
        const Hash model = ENTITY::GET_ENTITY_MODEL(ped);
        // MP персонажи: компонент 1 = маска
        if ((model == 0x9C9EFFD8 || model == 0x705E61F2) && PED::GET_PED_DRAWABLE_VARIATION(ped, 1) != 0)
            return true;

        const int prop0 = PED::GET_PED_PROP_INDEX(ped, 0, 0);
        if (model == 0x9B22DBAF) // Franklin
            return prop0 >= 8 && prop0 <= 14;
        if (model == 0x0D7114C9 || model == 0x9B810FA2) // Michael / Trevor
            return prop0 >= 14 && prop0 <= 20;
        return false;
    }

    void CapturePedDesc(Ped ped, warrants::PedDesc& d)
    {
        d.beardStyle = PED::GET_PED_DRAWABLE_VARIATION(ped, 1);
        d.beardColor = PED::GET_PED_TEXTURE_VARIATION(ped, 1);
        d.hairStyle = PED::GET_PED_DRAWABLE_VARIATION(ped, 2);
        d.hairColor = PED::GET_PED_TEXTURE_VARIATION(ped, 2);
        d.shirtStyle = PED::GET_PED_DRAWABLE_VARIATION(ped, 3);
        d.shirtColor = PED::GET_PED_TEXTURE_VARIATION(ped, 3);
        d.pantStyle = PED::GET_PED_DRAWABLE_VARIATION(ped, 4);
        d.pantColor = PED::GET_PED_TEXTURE_VARIATION(ped, 4);
        d.handStyle = PED::GET_PED_DRAWABLE_VARIATION(ped, 5);
        d.handColor = PED::GET_PED_TEXTURE_VARIATION(ped, 5);
        d.footStyle = PED::GET_PED_DRAWABLE_VARIATION(ped, 6);
        d.footColor = PED::GET_PED_TEXTURE_VARIATION(ped, 6);
        d.accessoryStyle = PED::GET_PED_DRAWABLE_VARIATION(ped, 8);
        d.accessoryColor = PED::GET_PED_TEXTURE_VARIATION(ped, 8);
        d.accessory2Style = PED::GET_PED_DRAWABLE_VARIATION(ped, 9);
        d.accessory2Color = PED::GET_PED_TEXTURE_VARIATION(ped, 9);
        d.hatExtraStyle = PED::GET_PED_PROP_INDEX(ped, 0, 0);
        d.hatExtraColor = PED::GET_PED_PROP_TEXTURE_INDEX(ped, 0);
        d.faceExtraStyle = PED::GET_PED_PROP_INDEX(ped, 1, 0);
        d.faceExtraColor = PED::GET_PED_PROP_TEXTURE_INDEX(ped, 1);
        d.earExtraStyle = PED::GET_PED_PROP_INDEX(ped, 2, 0);
        d.earExtraColor = PED::GET_PED_PROP_TEXTURE_INDEX(ped, 2);
    }

    void CaptureVehicleDesc(Vehicle veh, warrants::VehicleDesc& d)
    {
        const char* plate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(veh);
        d.plate = plate ? plate : "";
        VEHICLE::GET_VEHICLE_COLOURS(veh, &d.primaryColor, &d.secondaryColor);
    }

    void CompareDescriptions(Ped playerPed, Vehicle playerVeh)
    {
        if (s_vehWarrant.vehicleHash != 0 && playerVeh && ENTITY::GET_ENTITY_MODEL(playerVeh) == s_vehWarrant.vehicleHash)
        {
            float match = 0.0f;
            const char* plate = VEHICLE::GET_VEHICLE_NUMBER_PLATE_TEXT(playerVeh);
            if (plate && s_vehWarrant.vehicle.plate == plate) match += 0.25f;

            int pCol = 0, sCol = 0;
            VEHICLE::GET_VEHICLE_COLOURS(playerVeh, &pCol, &sCol);
            if (pCol == s_vehWarrant.vehicle.primaryColor)   match += 0.50f;
            if (sCol == s_vehWarrant.vehicle.secondaryColor) match += 0.25f;
            s_vehMatch = match * FreshnessMultiplier(s_vehWarrant);
        }
        else s_vehMatch = 0.0f;

        if (s_pedWarrant.pedHash != 0 && ENTITY::GET_ENTITY_MODEL(playerPed) == s_pedWarrant.pedHash)
        {
            float m = 0.0f;
            const auto& d = s_pedWarrant.ped;
            if (IsMaskedOrHelmet(playerPed))
            {
                if (d.hatExtraStyle == PED::GET_PED_PROP_INDEX(playerPed, 0, 0))         m += 0.20f;
                if (d.hatExtraColor == PED::GET_PED_PROP_TEXTURE_INDEX(playerPed, 0)) m += 0.15f;
            }
            else
            {
                if (d.beardStyle == PED::GET_PED_DRAWABLE_VARIATION(playerPed, 1)) m += 0.05f;
                if (d.beardColor == PED::GET_PED_TEXTURE_VARIATION(playerPed, 1))  m += 0.05f;
                if (d.hairStyle == PED::GET_PED_DRAWABLE_VARIATION(playerPed, 2)) m += 0.05f;
                if (d.hairColor == PED::GET_PED_TEXTURE_VARIATION(playerPed, 2))  m += 0.05f;
                if (d.hatExtraStyle == PED::GET_PED_PROP_INDEX(playerPed, 0, 0))         m += 0.05f;
                if (d.hatExtraColor == PED::GET_PED_PROP_TEXTURE_INDEX(playerPed, 0)) m += 0.05f;
                if (d.faceExtraStyle == PED::GET_PED_PROP_INDEX(playerPed, 1, 0))         m += 0.0125f;
                if (d.faceExtraColor == PED::GET_PED_PROP_TEXTURE_INDEX(playerPed, 1)) m += 0.0125f;
                if (d.earExtraStyle == PED::GET_PED_PROP_INDEX(playerPed, 2, 0))         m += 0.0125f;
                if (d.earExtraColor == PED::GET_PED_PROP_TEXTURE_INDEX(playerPed, 2)) m += 0.0125f;
            }
            if (d.shirtStyle == PED::GET_PED_DRAWABLE_VARIATION(playerPed, 3)) m += 0.10f;
            if (d.shirtColor == PED::GET_PED_TEXTURE_VARIATION(playerPed, 3))  m += 0.10f;
            if (d.pantStyle == PED::GET_PED_DRAWABLE_VARIATION(playerPed, 4)) m += 0.10f;
            if (d.pantColor == PED::GET_PED_TEXTURE_VARIATION(playerPed, 4))  m += 0.10f;
            if (d.handStyle == PED::GET_PED_DRAWABLE_VARIATION(playerPed, 5)) m += 0.0125f;
            if (d.handColor == PED::GET_PED_TEXTURE_VARIATION(playerPed, 5))  m += 0.0125f;
            if (d.footStyle == PED::GET_PED_DRAWABLE_VARIATION(playerPed, 6)) m += 0.0125f;
            if (d.footColor == PED::GET_PED_TEXTURE_VARIATION(playerPed, 6))  m += 0.0125f;
            if (d.accessoryStyle == PED::GET_PED_DRAWABLE_VARIATION(playerPed, 8)) m += 0.05f;
            if (d.accessoryColor == PED::GET_PED_TEXTURE_VARIATION(playerPed, 8))  m += 0.05f;
            if (d.accessory2Style == PED::GET_PED_DRAWABLE_VARIATION(playerPed, 9)) m += 0.05f;
            if (d.accessory2Color == PED::GET_PED_TEXTURE_VARIATION(playerPed, 9))  m += 0.05f;
            s_pedMatch = m * FreshnessMultiplier(s_pedWarrant);
        }
        else s_pedMatch = 0.0f;
    }
    void RemoveWarrantFromList(const warrants::Warrant& target)
    {
        s_warrants.erase(std::remove_if(s_warrants.begin(), s_warrants.end(), [&](const warrants::Warrant& w)
            {
                return w.pedHash == target.pedHash && w.vehicleHash == target.vehicleHash && w.issueMinutes == target.issueMinutes;
            }), s_warrants.end());
    }
    void ClearWarrant(warrants::Warrant w, bool notifyPlayer)
    {
        s_active = warrants::Warrant{};
        RemoveWarrantFromList(w);
        if (notifyPlayer && cfg::o.warrants.showNotifications)
        {
            char msg[256];
            if (w.pedHash && w.vehicleHash)
                snprintf(msg, sizeof(msg), "The Arrest Warrant on ~y~%s~w~ and on the ~y~%s~w~ has been lifted.",
                    CharacterName(w.pedHash), VehicleName(w.vehicleHash).c_str());
            else if (w.pedHash)
                snprintf(msg, sizeof(msg), "The Arrest Warrant on ~y~%s~w~ has been lifted.", CharacterName(w.pedHash));
            else if (w.vehicleHash)
                snprintf(msg, sizeof(msg), "The Arrest Warrant on the ~y~%s~w~ has been lifted.", VehicleName(w.vehicleHash).c_str());
            else msg[0] = '\0';
            if (msg[0]) notify::Notice("LSPD: ARREST WARRANT LIFTED", msg);
            if (cfg::o.displayHints)
            {
                if (w.pedHash)
                {
                    notify::Hint("Your Arrest Warrant has expired. You are now free to roam around without worries.");
                    notify::Hint("~g~The police have forgotten about you~w~.");
                }
                else if (w.vehicleHash)
                {
                    notify::Hint("Your vehicle's Arrest Warrant has expired. You are now free to roam around.");
                    notify::Hint("~g~The police have forgotten about your vehicle~w~.");
                }
            }
        }
        if (notifyPlayer && cfg::o.warrants.showBigMessages)
            notify::Big("WARRANT LIFTED", ui::BLUE);
    }
    void IssueWarrant(warrants::Warrant w)
    {
        if (w.wantedLevel <= 0 || (!w.pedHash && !w.vehicleHash)) return;
        w.issueMinutes = GameMinutes();
        w.checkTimeMs = cache::Now();
        if (cfg::o.warrants.showNotifications)
        {
            char msg[256];
            const std::string exp = FormatExpire(w);
            if (w.pedHash && w.vehicleHash)
                snprintf(msg, sizeof(msg), "Name: ~y~%s~wn~Model: ~y~%s~wn~Expiration: ~y~%s~w~",
                    CharacterName(w.pedHash), VehicleName(w.vehicleHash).c_str(), exp.c_str());
            else if (w.pedHash)
                snprintf(msg, sizeof(msg), "Name: ~y~%s~wn~Last Seen: ~y~%s~wn~Expiration: ~y~%s~w~",
                    CharacterName(w.pedHash), StreetAt(w.lastKnown).c_str(), exp.c_str());
            else
                snprintf(msg, sizeof(msg), "Model: ~y~%s~wn~Last Seen: ~y~%s~wn~Expiration: ~y~%s~w~",
                    VehicleName(w.vehicleHash).c_str(), StreetAt(w.lastKnown).c_str(), exp.c_str());
            notify::Notice("LSPD: ARREST WARRANT ISSUED", msg);
        }
        if (cfg::o.displayHints)
        {
            notify::Hint("You have escaped, but you're not safe yet.");
            if (w.pedHash)
            {
                notify::Hint("The Arrest Warrant has your appearance description. Change clothes to reduce recognition.");
                if (w.vehicleHash)
                    notify::Hint("The Arrest Warrant has your vehicle's description too. Ditch or modify it.");
                notify::Hint("You can also switch to another Character and wait for the Arrest Warrant to expire.");
            }
            else if (w.vehicleHash)
            {
                notify::Hint("You haven't been identified, but your vehicle has. Switch vehicles out of sight.");
            }
            notify::Hint("The closer the Arrest Warrant is to expire, the less likely cops will recognise you.");
        }
        if (cfg::o.warrants.showBigMessages)
            notify::Big("ESCAPED", ui::BLUE);
        s_warrants.push_back(w);
        s_active = warrants::Warrant{};
    }
    void CheckExpirationNotice(warrants::Warrant& w)
    {
        w.checkTimeMs = cache::Now();
        if (!cfg::o.warrants.showNotifications) return;
        char msg[256];
        const std::string exp = FormatExpire(w);
        if (w.pedHash && w.vehicleHash)
            snprintf(msg, sizeof(msg), "The Arrest Warrant for ~y~%s~w~ and the ~y~%s~w~ will expire in ~y~%s",
                CharacterName(w.pedHash), VehicleName(w.vehicleHash).c_str(), exp.c_str());
        else if (w.pedHash)
            snprintf(msg, sizeof(msg), "The Arrest Warrant for ~y~%s~w~ will expire in ~y~%s",
                CharacterName(w.pedHash), exp.c_str());
        else
            snprintf(msg, sizeof(msg), "The Arrest Warrant for the ~y~%s~w~ will expire in ~y~%s",
                VehicleName(w.vehicleHash).c_str(), exp.c_str());
        notify::Notice("LSPD: WARRANT EXPIRATION", msg);
    }
    void IdentifyPlayer(Ped playerPed)
    {
        const Hash model = ENTITY::GET_ENTITY_MODEL(playerPed);
        for (size_t i = 0; i < s_warrants.size(); ++i)
        {
            if (s_warrants[i].pedHash == model)
            {
                s_active.wantedLevel = std::max(s_active.wantedLevel, s_warrants[i].wantedLevel);
                s_active.chase = chase::Merge(s_active.chase, s_warrants[i].chase);
                if (!s_active.vehicleHash) s_active.vehicleHash = s_warrants[i].vehicleHash;
                s_active.pedHash = model;
                s_warrants.erase(s_warrants.begin() + i);
                wanted::Set(s_active.wantedLevel);
                chase::Restore(s_active.chase);
                break;
            }
        }
        const bool alreadyHad = s_active.pedHash != 0;
        s_active.pedHash = model;
        CapturePedDesc(playerPed, s_active.ped);
        s_pedWarrant = s_active;
        if (cfg::o.warrants.showNotifications)
        {
            char msg[256];
            if (alreadyHad)
                snprintf(msg, sizeof(msg), "Fleeing suspect has been identified as a previous suspect ~y~%s~w~.", CharacterName(model));
            else
                snprintf(msg, sizeof(msg), "Fleeing suspect has been identified as ~y~%s~w~.", CharacterName(model));
            notify::Notice("LSPD: SUSPECT IDENTIFIED", msg);
        }
        if (cfg::o.displayHints)
        {
            if (alreadyHad)
                notify::Hint("Previous arrest warrant has been combined with the current one.");
            else
                notify::Hint("Cops will be able to recognise you if you escape. Change clothes while out of sight.");
        }
        if (cfg::o.warrants.showBigMessages)
            notify::Big("IDENTIFIED", ui::GOLD);
    }
    void IdentifyVehicle(Vehicle playerVeh)
    {
        const Hash model = ENTITY::GET_ENTITY_MODEL(playerVeh);
        for (size_t i = 0; i < s_warrants.size(); ++i)
        {
            if (s_warrants[i].vehicleHash == model)
            {
                s_active.wantedLevel = std::max(s_active.wantedLevel, s_warrants[i].wantedLevel);
                s_active.chase = chase::Merge(s_active.chase, s_warrants[i].chase);
                if (!s_active.pedHash) s_active.pedHash = s_warrants[i].pedHash;
                s_active.vehicleHash = model;
                s_warrants.erase(s_warrants.begin() + i);
                wanted::Set(s_active.wantedLevel);
                chase::Restore(s_active.chase);
                break;
            }
        }
        const bool replacing = s_active.vehicleHash != 0 && s_active.vehicleHash != model;
        s_active.vehicleHash = model;
        CaptureVehicleDesc(playerVeh, s_active.vehicle);
        s_vehWarrant = s_active;
        if (cfg::o.warrants.showNotifications)
        {
            char msg[256];
            snprintf(msg, sizeof(msg), "Model: ~y~%s~w~~n~Plate: ~y~%s~w~",
                VehicleName(model).c_str(), s_active.vehicle.plate.c_str());
            notify::Notice(replacing ? "LSPD: NEW VEHICLE IDENTIFIED" : "LSPD: VEHICLE IDENTIFIED", msg);
        }
        if (cfg::o.displayHints)
            notify::Hint("The ~b~LSPD~w~ has identified your vehicle. Acquire a new vehicle out of sight to avoid recognition.");
        if (cfg::o.warrants.showBigMessages)
            notify::Big("VEHICLE IDENTIFIED", ui::GOLD);
    }
    void ResumeWarrant(warrants::Warrant w, bool pedSpotted, Ped playerPed)
    {
        s_active = w;
        RemoveWarrantFromList(w);
        const int targetStars = (cfg::o.warrants.rememberChase && w.wantedLevel > cache::Wanted()) ? w.wantedLevel : 2;
        wanted::Set(targetStars);
        if (cfg::o.warrants.rememberChase)
            chase::Restore(chase::Merge(chase::Current(), w.chase));
        if (pedSpotted)
        {
            if (cfg::o.warrants.showNotifications)
            {
                char msg[256];
                snprintf(msg, sizeof(msg), "~y~%s~w~ has been spotted on ~y~%s~w~.",
                    CharacterName(w.pedHash), StreetAt(ENTITY::GET_ENTITY_COORDS(playerPed, FALSE)).c_str());
                notify::Notice("LSPD: WANTED PERSON SPOTTED", msg);
            }
            if (cfg::o.displayHints) notify::Hint("You have been ~r~recognised~w~ by a cop. The chase will resume.");
            if (cfg::o.warrants.showBigMessages) notify::Big("SPOTTED", ui::RED);
        }
        else
        {
            if (cfg::o.warrants.showNotifications)
                notify::Notice("LSPD: WANTED VEHICLE SPOTTED", "A wanted vehicle has been spotted.");
            if (cfg::o.displayHints) notify::Hint("Your vehicle has been ~r~recognised~w~ by a cop. The chase will resume.");
            if (cfg::o.warrants.showBigMessages) notify::Big("VEHICLE SPOTTED", ui::RED);
        }
    }
}
namespace warrants
{
    void IssuePlayerWarrant()
    {
        const Ped playerPed = cache::PlayerPed();
        Warrant w;
        w.wantedLevel = 1;
        w.pedHash = ENTITY::GET_ENTITY_MODEL(playerPed);
        w.lastKnown = ENTITY::GET_ENTITY_COORDS(playerPed, FALSE);
        CapturePedDesc(playerPed, w.ped);
        IssueWarrant(w);
    }
    void ClearAll()
    {
        s_active = Warrant{};
        s_pedWarrant = Warrant{};
        s_vehWarrant = Warrant{};
        s_warrants.clear();
        s_markers.clear();
        witnesses::SetWarrantSearch(false, 0.0f, 0.0f);
        hud::state.pedWarrant = false;
        hud::state.vehicleWarrant = hud::VehicleKind::None;
        hud::state.showSpotted = false;
    }
    void Update()
    {
        if (!cfg::o.warrants.enabled)
        {
            witnesses::SetWarrantSearch(false, 0.0f, 0.0f);
            s_markers.clear();
            hud::state.pedWarrant = false;
            hud::state.vehicleWarrant = hud::VehicleKind::None;
            hud::state.showSpotted = false;
            return;
        }
        if (!s_timer.Due(cfg::o.timing.warrantMs)) return;
        const Player playerId = cache::PlayerId();
        const Ped playerPed = cache::PlayerPed();
        const Vehicle playerVeh = cache::PlayerVehicle();
        const int wantedLevel = cache::Wanted();
        const bool isWanted = wantedLevel > 0;
        // Арест или смерть игрока аннулируют текущий ордер
        if (!isWanted && (s_active.pedHash != 0 || s_active.vehicleHash != 0))
        {
            //const int sinceArrest = PLAYER::GET_TIME_SINCE_PLAYER_ARRESTED(playerId);
            //const int sinceDeath = PLAYER::GET_TIME_SINCE_PLAYER_DEATH(playerId);
            const int sinceArrest = PLAYER::GET_TIME_SINCE_LAST_ARREST();
            const int sinceDeath = PLAYER::GET_TIME_SINCE_LAST_DEATH();
            if ((sinceArrest >= 0 && sinceArrest < 10000) || (sinceDeath >= 0 && sinceDeath < 10000))
                ClearWarrant(s_active, true);
        }
        if (isWanted && !s_wasWanted)
        {
            hud::state.spotted = 0.0;
            hud::state.showSpotted = false;
            s_markers.clear();
        }
        else if (!isWanted && s_wasWanted)
        {
            if (s_active.wantedLevel > 0 && (s_active.pedHash != 0 || s_active.vehicleHash != 0))
            {
                s_active.chase = chase::Current();
                IssueWarrant(s_active);
            }
        }
        else
        {
            if (wantedLevel > s_active.wantedLevel && (s_active.pedHash != 0 || s_active.vehicleHash != 0))
                s_active.wantedLevel = wantedLevel;
            const Hash curPedModel = ENTITY::GET_ENTITY_MODEL(playerPed);
            const Hash curVehModel = playerVeh ? ENTITY::GET_ENTITY_MODEL(playerVeh) : 0;
            s_pedWarrant = (s_active.pedHash == curPedModel && curPedModel != 0) ? s_active : Warrant{};
            s_vehWarrant = (s_active.vehicleHash == curVehModel && curVehModel != 0) ? s_active : Warrant{};
            for (Warrant& w : s_warrants)
            {
                if (w.pedHash != 0 && w.pedHash == curPedModel) s_pedWarrant = w;
                if (w.vehicleHash != 0 && w.vehicleHash == curVehModel) s_vehWarrant = w;
            }
            const long long nowMin = GameMinutes();
            if (s_pedWarrant.wantedLevel > 0 && !isWanted && s_pedWarrant.pedHash != 0 && nowMin >= ExpireMinutes(s_pedWarrant))
            {
                ClearWarrant(s_pedWarrant, true);
                s_pedWarrant = Warrant{};
            }
            if (s_vehWarrant.wantedLevel > 0 && !isWanted && s_vehWarrant.vehicleHash != 0 && nowMin >= ExpireMinutes(s_vehWarrant))
            {
                ClearWarrant(s_vehWarrant, true);
                s_vehWarrant = Warrant{};
            }
            if (cfg::o.warrants.showNotifications && !isWanted)
            {
                const int nowMs = cache::Now();
                const int freqMs = cfg::o.warrants.warrantNoticeSec * 1000;
                const bool switched = (s_lastChar != 0 && s_lastChar != playerPed);
                if (s_pedWarrant.wantedLevel > 0 && (switched || nowMs - s_pedWarrant.checkTimeMs > freqMs))
                {
                    CheckExpirationNotice(s_pedWarrant);
                    for (auto& w : s_warrants) if (w.pedHash == s_pedWarrant.pedHash) w.checkTimeMs = nowMs;
                }
                else if (s_vehWarrant.wantedLevel > 0 && (switched || nowMs - s_vehWarrant.checkTimeMs > freqMs))
                {
                    CheckExpirationNotice(s_vehWarrant);
                    for (auto& w : s_warrants) if (w.vehicleHash == s_vehWarrant.vehicleHash) w.checkTimeMs = nowMs;
                }
            }

        }
        // Обновляем HUD ордеров
        hud::state.pedWarrant = s_pedWarrant.pedHash != 0;
        hud::state.vehicleWarrant = GetVehicleKind(s_vehWarrant.vehicleHash);
        // Опознание во время активной погони
        if (isWanted)
        {
            witnesses::SetWarrantSearch(false, 0.0f, 0.0f);
            if (s_active.pedHash == 0 && witnesses::MaxRecognition(false) >= 100.0)
                IdentifyPlayer(playerPed);
            if (playerVeh && s_active.vehicleHash != ENTITY::GET_ENTITY_MODEL(playerVeh) && witnesses::MaxRecognition(true) >= 100.0)
                IdentifyVehicle(playerVeh);
            if (witnesses::MaxRecognition(false) > 0.0 || witnesses::MaxRecognition(true) > 0.0)
                s_active.lastKnown = ENTITY::GET_ENTITY_COORDS(playerPed, FALSE);
        }
        // Поиск подозреваемого в мирном режиме (без звёзд)
        const bool hasActiveSearch = !isWanted && (s_pedWarrant.pedHash != 0 || s_vehWarrant.vehicleHash != 0);
        s_markers.clear();
        hud::state.showSpotted = false;
        if (hasActiveSearch)
        {
            if (s_descTimer.Due(DESC_CHECK_MS))
                CompareDescriptions(playerPed, playerVeh);
            witnesses::SetWarrantSearch(true, s_pedMatch, s_vehMatch);
            double maxSpotted = 0.0;
            bool pedSpottedWinner = false;
            const Vector3 pPos = ENTITY::GET_ENTITY_COORDS(playerPed, FALSE);
            const bool playerOnFoot = playerVeh == 0;
            for (witnesses::Witness& cop : witnesses::Cops())
            {
                double cur = 0.0;
                bool isPed = false;
                if (s_pedWarrant.pedHash != 0 && s_vehWarrant.vehicleHash != 0)
                {
                    cur = std::max(cop.spotted, cop.vehicleSpotted);
                    isPed = cop.spotted > cop.vehicleSpotted;
                }
                else if (s_vehWarrant.vehicleHash != 0) cur = cop.vehicleSpotted;
                else if (s_pedWarrant.pedHash != 0) { cur = cop.spotted; isPed = true; }
                if (cop.recognition > 0.0 || cop.vehicleRecognition > 0.0)
                    hud::state.showSpotted = true;
                if (cur <= 0.0) continue;
                // Реакция пеших копов при узнавании игрока
                if (playerOnFoot && !PED::IS_PED_IN_ANY_VEHICLE(cop.ped, FALSE))
                {
                    if (cop.spotted >= 30.0 && cop.distance < 30.0f)
                    {
                        TASK::TASK_GO_TO_ENTITY(cop.ped, playerPed, -1, 3.0f, 1.5f, 1073741824, 0);
                        cop.lastKnown = pPos;
                        cop.hasLastKnown = true;
                    }
                    else if (cop.spotted >= 20.0 && cop.distance < 30.0f)
                        TASK::TASK_TURN_PED_TO_FACE_ENTITY(cop.ped, playerPed, 2000);
                    else if (cop.spotted >= 10.0 && cop.distance < 30.0f)
                        TASK::TASK_LOOK_AT_ENTITY(cop.ped, playerPed, 2000, 0, 2);
                }
                if (cfg::o.warrants.showSpottedIndicators)
                {
                    ui::Color col = ui::GREEN;
                    if (cur >= 70.0) col = ui::RED;
                    else if (cur >= 50.0) col = ui::ORANGE;
                    else if (cur >= 20.0) col = ui::GOLD;
                    else if (cur > 5.0) col = ui::BLUE;
                    s_markers.push_back({ cop.ped, col });
                }
                if (cur > maxSpotted)
                {
                    maxSpotted = cur;
                    pedSpottedWinner = isPed;
                }
            }
            hud::state.spotted = maxSpotted;
            if (maxSpotted >= 100.0)
            {
                witnesses::SetWarrantSearch(false, 0.0f, 0.0f);
                s_markers.clear();
                hud::state.showSpotted = false;
                ResumeWarrant(pedSpottedWinner ? s_pedWarrant : s_vehWarrant, pedSpottedWinner, playerPed);
            }
        }
        else
        {
            witnesses::SetWarrantSearch(false, 0.0f, 0.0f);
            hud::state.spotted = 0.0;
        }
        s_wasWanted = isWanted;
        s_lastChar = playerPed;
    }
    void DrawMarkers()
    {
        if (!cfg::o.warrants.enabled || !cfg::o.warrants.showSpottedIndicators || s_markers.empty()) return;
        for (const Marker& m : s_markers)
        {
            if (!ENTITY::DOES_ENTITY_EXIST(m.ped) || ENTITY::IS_ENTITY_DEAD(m.ped, FALSE)) continue;
            const Vector3 pos = ENTITY::GET_ENTITY_COORDS(m.ped, FALSE);
            GRAPHICS::DRAW_MARKER(20, pos.x, pos.y, pos.z + 1.35f,
                0.0f, 0.0f, 0.0f, 0.0f, 180.0f, 0.0f,
                0.45f, 0.45f, 0.45f,
                m.color.r, m.color.g, m.color.b, 220,
                TRUE, FALSE, 2, TRUE, nullptr, nullptr, FALSE);
        }
    }
    // --- Сохранение и загрузка ордеров в общий INI файл ---
    std::string SerializeIni()
    {
        std::string out;
        char buf[256];
        for (size_t i = 0; i < s_warrants.size(); ++i)
        {
            const Warrant& w = s_warrants[i];
            snprintf(buf, sizeof(buf), "\r\n[Warrant.%zu]\r\n", i);
            out += buf;
            snprintf(buf, sizeof(buf), "WantedLevel=%d\r\nIssueMinutes=%lld\r\nPedHash=0x%08X\r\nVehicleHash=0x%08X\r\n",
                w.wantedLevel, w.issueMinutes, w.pedHash, w.vehicleHash);
            out += buf;
            snprintf(buf, sizeof(buf), "Plate=%s\r\nPrimaryColor=%d\r\nSecondaryColor=%d\r\n",
                w.vehicle.plate.c_str(), w.vehicle.primaryColor, w.vehicle.secondaryColor);
            out += buf;
            snprintf(buf, sizeof(buf), "ChaseDuration=%d\r\nChasePIT=%d\r\nChaseLethal=%d\r\n",
                w.chase.duration, w.chase.pit ? 1 : 0, w.chase.lethal ? 1 : 0);
            out += buf;
            const auto& p = w.ped;
            snprintf(buf, sizeof(buf), "PedComp=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\r\n",
                p.beardStyle, p.beardColor, p.hairStyle, p.hairColor,
                p.shirtStyle, p.shirtColor, p.pantStyle, p.pantColor,
                p.handStyle, p.handColor, p.footStyle, p.footColor,
                p.accessoryStyle, p.accessoryColor, p.accessory2Style, p.accessory2Color,
                p.hatExtraStyle, p.hatExtraColor, p.faceExtraStyle, p.faceExtraColor,
                p.earExtraStyle, p.earExtraColor);
            out += buf;
        }
        return out;
    }
    void BeginLoadIni()
    {
        ClearAll();
    }
    void ApplyIniLine(int index, const std::string& key, const std::string& value)
    {
        if (index < 0 || index > 32) return;
        if (static_cast<size_t>(index) >= s_warrants.size())
            s_warrants.resize(static_cast<size_t>(index) + 1);
        Warrant& w = s_warrants[index];
        if (key == "Plate") { w.vehicle.plate = value; return; }
        if (key == "PedComp")
        {
            auto& p = w.ped;
            sscanf_s(value.c_str(), "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
                &p.beardStyle, &p.beardColor, &p.hairStyle, &p.hairColor,
                &p.shirtStyle, &p.shirtColor, &p.pantStyle, &p.pantColor,
                &p.handStyle, &p.handColor, &p.footStyle, &p.footColor,
                &p.accessoryStyle, &p.accessoryColor, &p.accessory2Style, &p.accessory2Color,
                &p.hatExtraStyle, &p.hatExtraColor, &p.faceExtraStyle, &p.faceExtraColor,
                &p.earExtraStyle, &p.earExtraColor);
            return;
        }
        const long long v = std::strtoll(value.c_str(), nullptr, 0);
        if (key == "WantedLevel")    w.wantedLevel = static_cast<int>(v);
        else if (key == "IssueMinutes")   w.issueMinutes = v;
        else if (key == "PedHash")        w.pedHash = static_cast<Hash>(v);
        else if (key == "VehicleHash")    w.vehicleHash = static_cast<Hash>(v);
        else if (key == "PrimaryColor")   w.vehicle.primaryColor = static_cast<int>(v);
        else if (key == "SecondaryColor") w.vehicle.secondaryColor = static_cast<int>(v);
        else if (key == "ChaseDuration")  w.chase.duration = static_cast<int>(v);
        else if (key == "ChasePIT")       w.chase.pit = v != 0;
        else if (key == "ChaseLethal")    w.chase.lethal = v != 0;
    }
    void EndLoadIni()
    {
        s_warrants.erase(std::remove_if(s_warrants.begin(), s_warrants.end(), [](const Warrant& w)
            {
                return w.wantedLevel <= 0 || (!w.pedHash && !w.vehicleHash);
            }), s_warrants.end());
    }
}