#include "../data/wanted.h"
#include "../data/cache.h"
#include "../data/config.h"

namespace
{
    int  s_level = 0;
    int  s_max = 5;
    bool s_was = false;
    bool s_controlling = false;
    Every s_timer;

    bool Full() { return cfg::o.chase.wantedMode == cfg::WANTED_FULL; }

    void Apply(int level)
    {
        const Player p = cache::PlayerId();
        PLAYER::SET_PLAYER_WANTED_LEVEL(p, level, FALSE);
        PLAYER::SET_PLAYER_WANTED_LEVEL_NOW(p, FALSE);
    }
}

namespace wanted
{
    void SetMax(int level)
    {
        s_max = level;
        PLAYER::SET_MAX_WANTED_LEVEL(level);
    }

    void Set(int level)
    {
        level = level < 0 ? 0 : level > 5 ? 5 : level;
        if (Full())
        {
            if (level > s_max) SetMax(level);
            s_level = level;
            s_controlling = true;
        }
        Apply(level);
    }

    int Level() { return Full() && s_was ? s_level : cache::Wanted(); }

    void Update()
    {
        if (!s_timer.Due(cfg::o.timing.wantedMs)) return;

        if (!cfg::o.chase.enabled || !Full())
        {
            // мод выключили или перевели в Passive - снять своё ограничение
            if (s_controlling) SetMax(5);
            s_controlling = false;
            s_was = false;
            return;
        }

        const int level = cache::Wanted();
        const bool isWanted = level > 0 || PLAYER::ARE_PLAYER_STARS_GREYED_OUT(cache::PlayerId());

        if (isWanted && !s_was)
        {
            s_controlling = true;
            s_level = level;
            SetMax(level);
        }
        else if (!isWanted && s_was)
        {
            s_level = 0;
            SetMax(5);
            s_controlling = false;
        }
        else if (isWanted)
        {
            if (PLAYER::GET_MAX_WANTED_LEVEL() != s_max) SetMax(s_max);
            else if (level != s_level) Apply(s_level);
        }
        s_was = isWanted;
    }
}
