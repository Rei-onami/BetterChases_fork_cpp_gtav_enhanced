#define NOMINMAX
#include "../data/chase.h"
#include "../data/cache.h"
#include "../data/crimes.h"
#include "../data/dispatch.h"
#include "../data/hud.h"
#include "../data/notify.h"
#include "../data/wanted.h"
#include <algorithm>

namespace
{
    chase::Record s_record;
    bool      s_active = false;
    bool      s_busting = false;
    long long s_begin = 0;
    int       s_carried = 0;
    Every     s_timer;
    Every     s_clockTimer;

    // игровые дата и время в минутах
    long long GameMinutes()
    {
        int y = CLOCK::GET_CLOCK_YEAR();
        const int m = CLOCK::GET_CLOCK_MONTH() + 1;       // в игре месяцы с нуля
        const int d = CLOCK::GET_CLOCK_DAY_OF_MONTH();
        y -= m <= 2;
        const int era = y / 400;
        const int yoe = y - era * 400;
        const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        const long long days = era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return days * 1440 + CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES();
    }

    void Start()
    {
        s_active = true;
        s_begin = GameMinutes();
        s_carried = s_record.duration;
        if (!s_record.start) s_record.start = s_begin;
    }

    void End()
    {
        s_active = false;
        s_busting = false;
        s_record = chase::Record();
        crimes::Reset();
        dispatch::Reset();
        hud::state.pitAuthorized = hud::state.lethalAuthorized = false;
    }

    // Уклонение: только первая подходящая фаза, по порядку
    void Escalate(Report& r)
    {
        static const char* texts[4] = {
            "Suspect is refusing to stop",
            "Suspect is continuing to refuse to stop",
            "Suspect shows no sign of stopping",
            "Suspect still shows no sign of stopping" };
        static const char* hints[4] = {
            "The chase has gone on too long and is escalating.",
            "The chase has gone on too long and is continuing to escalate.",
            "You have continued to elude the police with no sign of stopping.",
            "You have continued to elude the police with no sign of stopping." };

        int needed = 0;
        for (int i = 0; i < 4; ++i)
        {
            const cfg::Phase& p = cfg::o.phase[i];
            needed += p.length;
            if (!p.enabled || s_record.fleeing[i] || s_record.duration <= needed) continue;

            if (chase::Raise(r, p.wantedLevel, p.pit, p.lethal, p.backup))
            {
                s_record.fleeing[i] = true;
                r.title = "Fleeing";
                r.text = texts[i];
                if (cfg::o.displayHints) notify::Hint(hints[i]);
            }
            return;
        }
    }

    // разрешения, которые даёт сам уровень розыска
    void StarAuthorization(Report& r)
    {
        const int level = wanted::Level();
        if (level < 1 || level > 5) return;
        const cfg::Star& star = cfg::o.star[level - 1];

        if (!s_record.pit && !r.pit) r.pit = star.pit;
        else if (!s_record.lethal && !r.lethal) r.lethal = star.lethal;

        if ((r.pit || r.lethal) && r.title.empty())
        {
            r.title = "Dangerous Suspect";
            r.text = "Suspect is behaving dangerously";
        }
    }

    void Announce(Report& r)
    {
        if (r.lethal)
        {
            s_record.lethal = true;
            r.text += ", ~r~deadly force~w~ has been authorized";
        }
        if (r.pit)
        {
            s_record.pit = true;
            r.text += ", ~y~PIT~w~ has been authorized";
            if (cfg::o.displayHints)
            {
                notify::Hint("~y~PIT~w~ has been authorized.");
                notify::Hint("Cops will now ~y~ram you~w~ at will.");
                notify::Hint("However, they will still refrain from doing so in ~y~populated areas~w~.");
            }
            if (cfg::o.chase.showBigMessages) notify::Big("PIT AUTHORIZED", ui::GOLD);
        }

        dispatch::RequestBackup(r);

        if (cfg::o.chase.showNotifications)
        {
            std::string title = "LSPD: " + r.title;
            for (char& c : title) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
            r.text += "~w~.";
            notify::Notice(title.c_str(), r.text.c_str());
        }
    }

    void Tick()
    {
        if (s_clockTimer.Due(1000))    // игровая минута идёт 2 секунды
            s_record.duration = s_carried + static_cast<int>(std::max(0LL, GameMinutes() - s_begin));

        Report r;
        r.current = r.wanted = wanted::Level();

        if (cfg::o.escalationEnabled && !s_busting) Escalate(r);
        crimes::Check(r);
        StarAuthorization(r);
        if (!r.title.empty()) Announce(r);

        hud::state.pitAuthorized = s_record.pit;
        hud::state.lethalAuthorized = s_record.lethal;
    }
}

namespace chase
{
    Record& Current() { return s_record; }
    bool Active() { return s_active; }
    void SetBusting(bool value) { s_busting = value; }

    void Restore(const Record& r)
    {
        s_record = r;
        s_carried = r.duration;
        if (s_active) s_begin = GameMinutes();
    }

    Record Merge(const Record& a, const Record& b)
    {
        Record m;
        for (int i = 0; i < 4; ++i) m.fleeing[i] = a.fleeing[i] || b.fleeing[i];
        for (int i = 0; i < cfg::CRIME_COUNT; ++i) m.crime[i] = a.crime[i] || b.crime[i];
        m.pit = a.pit || b.pit;
        m.lethal = a.lethal || b.lethal;
        m.duration = a.duration + b.duration;
        m.start = !a.start ? b.start : !b.start ? a.start : std::min(a.start, b.start);
        return m;
    }

    bool Raise(Report& r, int wantedLevel, bool pit, bool lethal, bool backup)
    {
        bool any = false;
        if (wantedLevel > 0 && r.wanted < wantedLevel) { r.wanted = wantedLevel; any = true; }
        if (pit && !s_record.pit)       { r.pit = true; any = true; }
        if (lethal && !s_record.lethal) { r.lethal = true; any = true; }
        if (backup)                     { ++r.backup; any = true; }
        return any;
    }

    void Update()
    {
        bool wantedNow = false;
        if (cfg::o.chase.enabled)
        {
            wantedNow = cache::Wanted() > 0;
            // мигающие звёзды: спрашиваем только если погоня уже шла
            if (!wantedNow && s_active) wantedNow = PLAYER::ARE_PLAYER_STARS_GREYED_OUT(cache::PlayerId()) != 0;
        }

        if (!wantedNow)
        {
            if (s_active) End();
            return;
        }
        if (!s_active) Start();

        crimes::Frame();
        if (s_timer.Due(cfg::o.timing.crimesMs)) Tick();
        dispatch::Update();
    }
}
