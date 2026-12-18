#include "../data/hud.h"
#include "../data/ui.h"
#include "../data/cache.h"
#include "../data/config.h"
#include <cstdio>

namespace hud
{
    State state;
}

namespace
{
    void Badge(float x, float y, float w, const char* label, ui::Color c)
    {
        ui::Rect(x, y, w, 18, c);
        ui::Text(label, x + w * 0.5f, y - 2, 0.30f, ui::WHITE, 0, true);
    }

    // цвет полосы по персонажу; модель читается не чаще раза в секунду
    ui::Color CharacterColor()
    {
        static Every timer;
        static ui::Color color = ui::GREY;
        if (timer.Due(1000))
        {
            switch (ENTITY::GET_ENTITY_MODEL(cache::PlayerPed()))
            {
            case 0x0D7114C9: color = ui::BLUE;   break;  // Michael
            case 0x9B22DBAF: color = ui::GREEN;  break;  // Franklin
            case 0x9B810FA2: color = ui::ORANGE; break;  // Trevor
            default:         color = ui::GREY;   break;
            }
        }
        return color;
    }

    const char* KindLabel(hud::VehicleKind k)
    {
        switch (k)
        {
        case hud::VehicleKind::Car:   return "CAR";
        case hud::VehicleKind::Bike:  return "BIKE";
        case hud::VehicleKind::Boat:  return "BOAT";
        case hud::VehicleKind::Plane: return "PLANE";
        case hud::VehicleKind::Heli:  return "HELI";
        default:                      return "";
        }
    }
}

namespace hud
{
    void Draw(bool preview)
    {
        const auto& chase = cfg::o.chase;
        const auto& w = cfg::o.warrants;

        const bool icons = chase.showHud && (state.pitAuthorized || state.lethalAuthorized);
        const bool warrant = w.showHud && (state.pedWarrant || state.vehicleWarrant != VehicleKind::None);
        const bool meter = w.showSpottedMeter && state.showSpotted;

        // нечего рисовать - ни одного натива
        if (!preview && !icons && !warrant && !meter) return;
        if (HUD::IS_HUD_HIDDEN() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;

        if (preview || (icons && cache::Wanted() > 0))
        {
            const float x = static_cast<float>(chase.iconX), y = static_cast<float>(chase.iconY);
            if (preview || state.lethalAuthorized) Badge(965 + x, 5 + y, 45, "FIRE", ui::RED);
            if (preview || state.pitAuthorized)    Badge(1015 + x, 5 + y, 40, "PIT", ui::ORANGE);
        }

        if (preview || warrant)
        {
            const bool wanted = cache::Wanted() > 0 || PLAYER::ARE_PLAYER_STARS_GREYED_OUT(cache::PlayerId());
            const float bx = 1040.0f + w.barX, by = 692.0f + w.barY;
            ui::Rect(bx, by, 230, 22, wanted ? ui::RED : CharacterColor());

            const float ix = 1044.0f + w.iconX, iy = 694.0f + w.iconY;
            if (preview || state.vehicleWarrant != VehicleKind::None)
                Badge(ix, iy, 42, preview ? "CAR" : KindLabel(state.vehicleWarrant), ui::BLACK);
            if (preview || state.pedWarrant)
                Badge(ix + 45, iy, 30, "PED", ui::BLACK);

            ui::Text(wanted ? "SUSPECT WANTED" : "WARRANT ACTIVE",
                     1130.0f + w.textX, 692.0f + w.textY, 0.32f);
        }

        if (preview || meter)
        {
            const double v = preview ? 45.0 : state.spotted;
            char text[32];
            snprintf(text, sizeof(text), "COP SEES %.0f%%", v);
            ui::Rect(1135, 655, 130, 30, ui::BLACK);
            ui::Rect(1139, 678, static_cast<float>(v) * 1.22f, 4, v >= 70 ? ui::RED : ui::GOLD);
            ui::Text(text, 1200, 656, 0.30f, ui::WHITE, 0, true);
        }
    }
}
