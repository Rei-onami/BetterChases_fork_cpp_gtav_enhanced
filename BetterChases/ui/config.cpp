#include "../data/config.h"
#include "../data/warrants.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cfg
{
    Settings o;
}

namespace
{
    using cfg::Option;
    using cfg::Type;

    std::wstring s_iniPath;
    std::vector<Option> s_options;
    std::string s_page;

    void AddB(const char* key, const char* label, bool& v)
    {
        s_options.push_back({ s_page, key, label, Type::Bool, &v, 0, 1, 1 });
    }

    void AddI(const char* key, const char* label, int& v, int min, int max, int step = 1)
    {
        s_options.push_back({ s_page, key, label, Type::Int, &v, min, max, step });
    }

    void AddT(const char* key, const char* label, int& v, Type type, int max)
    {
        s_options.push_back({ s_page, key, label, type, &v, 0, max, 1 });
    }

    // Порядок строк здесь = порядок пунктов в меню и в INI.
    void Build()
    {
        auto& s = cfg::o;

        s_page = "";
        AddB("DisplayHints", "Display Hints", s.displayHints);
        AddI("NotifyBgOpacity", "Notify BG Opacity %", s.notifyBgOpacity, 0, 100, 5);

        s_page = "Better Chases";
        AddB("Enabled", "Module Enabled", s.chase.enabled);
        AddT("WantedLevelControl", "Wanted Control", s.chase.wantedMode, Type::WantedMode, 1);
        AddB("CopsManageTraffic", "Cops Manage Traffic", s.chase.copsManageTraffic);
        AddB("WreckedCopsStopChasing", "Wrecked Cops Stop", s.chase.wreckedCopsStop);
        AddB("DisallowCopCommandeering", "Cops Won't Commandeer", s.chase.noCommandeering);
        AddB("CopsCanOffroad", "Cops Can Offroad", s.chase.copsCanOffroad);
        AddB("CopsCanOffroadFull", "Cops Full Offroad (No Roads)", s.chase.copsCanOffroadFull);
        AddI("OffroadNodeDist", "Offroad Road Dist (m)", s.chase.offroadNodeDist, 15, 150, 5);
        AddI("ActiveCopRadiusOffRoad", "Offroad Cop Radius (m)", s.chase.activeCopRadiusOffRoad, 50, 500, 10);
        AddB("RequirePITAuthorization", "Require PIT Auth", s.chase.requirePit);
        AddB("RequireLethalForceAuthorization", "Require Lethal Auth", s.chase.requireLethal);
        AddB("AllowBustOpportunity", "Extra Bust Opportunity", s.chase.allowBust);
        AddB("ShowNotifications", "Notifications", s.chase.showNotifications);
        AddB("ShowBigMessages", "Big Messages", s.chase.showBigMessages);

        s_page = "Better Chases/HUD";
        AddB("ShowHUD", "PIT & Lethal HUD", s.chase.showHud);
        AddI("IconOffsetX", "Icon Offset X", s.chase.iconX, -2000, 2000, 5);
        AddI("IconOffsetY", "Icon Offset Y", s.chase.iconY, -2000, 2000, 5);

        s_page = "Better Chases/Chase Escalates";
        AddB("Enabled", "Feature Enabled", s.escalationEnabled);
        const char* phases[4] = { "Phase One", "Phase Two", "Phase Three", "Phase Four" };
        for (int i = 0; i < 4; ++i)
        {
            cfg::Phase& p = s.phase[i];
            s_page = std::string("Better Chases/Chase Escalates/") + phases[i];
            AddB("Enabled", "Feature Enabled", p.enabled);
            AddI("Length", "Chase Time (game min)", p.length, 1, 359);
            AddI("WantedLevel", "Wanted Level", p.wantedLevel, 0, 5);
            AddB("PITAuthorized", "PIT Authorization", p.pit);
            AddB("LethalForceAuthorized", "Lethal Authorization", p.lethal);
            AddB("RequestBackup", "Request Backup", p.backup);
        }

        const char* crimes[cfg::CRIME_COUNT] = { "Grand Theft Auto", "Stolen Vehicle", "Speeding",
            "Reckless Driving", "Armed Suspect", "Aiming Weapon", "Assault", "Police Assault",
            "Shooting", "Murder", "Police Murder" };
        for (int i = 0; i < cfg::CRIME_COUNT; ++i)
        {
            cfg::Crime& c = s.crime[i];
            s_page = std::string("Better Chases/Crimes/") + crimes[i];
            AddB("Enabled", "Feature Enabled", c.enabled);
            AddI("MaxWantedLevel", "Max Wanted Level", c.maxWantedLevel, 0, 5);
            AddI("PoliceWitnessThreshold", "Witness Threshold %", c.witnessThreshold, 0, 99);
            AddI("WantedLevel", "Wanted Level", c.wantedLevel, 0, 5);
            AddB("PITAuthorized", "PIT Authorization", c.pit);
            AddB("LethalForceAuthorized", "Lethal Authorization", c.lethal);
            AddB("RequestBackup", "Request Backup", c.backup);
            if (i == cfg::SPEEDING || i == cfg::RECKLESS)
                AddI("Speed", "Speed Threshold (m/s)", c.speed, 1, 100);
        }

        s_page = "Better Chases/Cop Dispatch";
        AddB("Enabled", "Feature Enabled", s.dispatchEnabled);
        AddB("IgnoreDistantCops", "Ignore Distant Cops", s.ignoreDistantCops);
        AddI("ActiveCopRadius", "Active Cop Radius (m)", s.activeCopRadius, 50, 500, 10);
        const char* stars[5] = { "One Star", "Two Star", "Three Star", "Four Star", "Five Star" };
        for (int i = 0; i < 5; ++i)
        {
            cfg::Star& st = s.star[i];
            s_page = std::string("Better Chases/Cop Dispatch/") + stars[i];
            AddI("GroundMin", "Ground Min", st.groundMin, -1, 19);
            AddI("GroundMax", "Ground Max", st.groundMax, -1, 19);
            AddI("AirMin", "Air Min", st.airMin, -1, 19);
            AddB("PITAuthorized", "PIT Authorization", st.pit);
            AddB("LethalForceAuthorized", "Lethal Authorization", st.lethal);
        }

        s_page = "Better Chases/Debug";
        AddB("ShowWitnesses", "Show Witnesses", s.debugWitnesses);

        auto& w = s.warrants;
        s_page = "Arrest Warrants";
        AddB("Enabled", "Module Enabled", w.enabled);
        AddI("SpotSpeed", "Overall Spot Speed %", w.spotSpeed, 10, 309, 5);
        AddI("ExpirationMinMatch", "Expire Min Vigilance %", w.expirationMinMatch, 0, 100, 5);
        AddI("WarrantNoticeSec", "Expire Notice Interval (s)", w.warrantNoticeSec, 10, 3600, 10);
        AddB("RememberChase", "Remember Chase", w.rememberChase);
        AddB("ShowNotifications", "Notifications", w.showNotifications);
        AddB("ShowBigMessages", "Big Messages", w.showBigMessages);

        s_page = "Arrest Warrants/Warrant Length";
        const char* lenKeys[5] = { "OneStar", "TwoStar", "ThreeStar", "FourStar", "FiveStar" };
        for (int i = 0; i < 5; ++i)
            AddI(lenKeys[i], stars[i], w.length[i], 1, 672);

        s_page = "Arrest Warrants/HUD";
        AddB("ShowHUD", "Warrant HUD", w.showHud);
        AddB("ShowSpottedMeter", "Spotted Meter", w.showSpottedMeter);
        AddB("ShowSpottedIndicators", "Spotted Markers", w.showSpottedIndicators);
        AddI("IconOffsetX", "Icon Offset X", w.iconX, -2000, 2000, 5);
        AddI("IconOffsetY", "Icon Offset Y", w.iconY, -2000, 2000, 5);
        AddI("TextOffsetX", "Text Offset X", w.textX, -2000, 2000, 5);
        AddI("TextOffsetY", "Text Offset Y", w.textY, -2000, 2000, 5);
        AddI("GradientOffsetX", "Bar Offset X", w.barX, -2000, 2000, 5);
        AddI("GradientOffsetY", "Bar Offset Y", w.barY, -2000, 2000, 5);

        s_page = "Controls";
        AddT("MenuKey1", "Menu Key 1 (hold)", s.menuKey1, Type::Key, 255);
        AddT("MenuKey2", "Menu Key 2", s.menuKey2, Type::Key, 255);
        AddT("PadButton1", "Pad Button 1 (hold)", s.padButton1, Type::PadButton, 337);
        AddT("PadButton2", "Pad Button 2", s.padButton2, Type::PadButton, 337);
        AddT("SurrenderKey", "Surrender Key", s.surrenderKey, Type::Key, 255);
        AddT("SurrenderButton", "Surrender Pad Button", s.surrenderButton, Type::PadButton, 337);

        auto& t = s.timing;
        s_page = "Timing";
        AddI("PadPollMs", "Pad Combo Poll ms", t.padPollMs, 0, 500, 10);
        AddI("WantedMs", "Wanted Check ms", t.wantedMs, 0, 2000, 10);
        AddI("PedSnapshotMs", "Ped Snapshot ms", t.pedSnapshotMs, 100, 2000, 50);
        AddI("WitnessMs", "Witness Accumulate ms", t.witnessMs, 100, 1000, 50);
        AddI("WitnessTrackMs", "Cop Blink Track ms", t.witnessTrackMs, 150, 2000, 50);
        AddI("WitnessSearchMs", "Cop Search Ray ms", t.witnessSearchMs, 150, 2000, 50);
        AddI("CopStateMs", "Cop Near Info Age ms", t.copStateMs, 100, 2000, 50);
        AddI("CopFarStateMs", "Cop Far Info Age ms", t.copFarStateMs, 300, 5000, 100);
        AddI("CopLodDist", "Cop LOD Distance (m)", t.copLodDist, 30, 300, 10);
        AddI("CopsPerFrame", "Cops Updated / Frame", t.copsPerFrame, 1, 10);
        AddI("CrimePedsPerTick", "Crime Peds / Check", t.crimePedsPerTick, 4, 128, 4);
        AddI("CrimesMs", "Crimes ms", t.crimesMs, 50, 1000, 10);
        AddI("DispatchMs", "Dispatch ms", t.dispatchMs, 100, 3000, 50);
        AddI("OffroadCheckMs", "Offroad Check ms", t.offroadCheckMs, 250, 5000, 100);
        AddI("CopScanMs", "Cop Target Scan ms", t.copScanMs, 0, 1000, 10);
        AddI("DrivingTacticsMs", "Driving Tactics ms", t.drivingTacticsMs, 0, 200, 5);
        AddI("TaserMs", "Taser Reapply ms", t.taserMs, 0, 1000, 10);
        AddI("PopulatedMs", "Populated Area ms", t.populatedMs, 100, 3000, 50);
        AddI("SurrenderMs", "Surrender Check ms", t.surrenderMs, 0, 1000, 10);
        AddI("WarrantMs", "Warrant Check ms", t.warrantMs, 50, 2000, 10);
    }

    std::string Section(const std::string& page)
    {
        if (page.empty()) return "General";
        std::string s = page;
        for (char& c : s) if (c == '/') c = '.';
        return s;
    }

    std::string Trim(const std::string& s)
    {
        const size_t a = s.find_first_not_of(" \t\r");
        if (a == std::string::npos) return "";
        const size_t b = s.find_last_not_of(" \t\r");
        return s.substr(a, b - a + 1);
    }

    void Apply(const std::string& section, const std::string& key, const std::string& value)
    {
        for (const Option& opt : s_options)
        {
            if (_stricmp(opt.key, key.c_str()) != 0) continue;
            if (_stricmp(Section(opt.page).c_str(), section.c_str()) != 0) continue;

            char* end = nullptr;
            const long v = std::strtol(value.c_str(), &end, 0);   // понимает и 0x76
            if (end == value.c_str()) return;                     // не число - оставляем как было
            if (opt.type == Type::Bool) { *static_cast<bool*>(opt.ptr) = v != 0; return; }
            *static_cast<int*>(opt.ptr) = v < opt.min ? opt.min : v > opt.max ? opt.max : static_cast<int>(v);
            return;
        }
    }
}

namespace cfg
{
    const std::vector<Option>& Options() { return s_options; }

    void Init(void* hModule)
    {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(static_cast<HMODULE>(hModule), path, MAX_PATH);
        s_iniPath = path;
        const size_t dot = s_iniPath.find_last_of(L'.');
        if (dot != std::wstring::npos) s_iniPath.erase(dot);
        s_iniPath += L".ini";
        if (s_options.empty()) Build();
    }

    bool Load()
    {
        HANDLE f = CreateFileW(s_iniPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;

        warrants::BeginLoadIni();

        std::string text;
        char buf[4096];
        DWORD got = 0;
        while (ReadFile(f, buf, sizeof(buf), &got, nullptr) && got > 0 && text.size() < 1000000)
            text.append(buf, got);
        CloseHandle(f);

        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);

        std::string section;
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t eol = text.find('\n', pos);
            if (eol == std::string::npos) eol = text.size();
            const std::string line = Trim(text.substr(pos, eol - pos));
            pos = eol + 1;

            if (line.empty() || line[0] == ';') continue;
            if (line[0] == '[')
            {
                const size_t close = line.find(']');
                if (close != std::string::npos) section = line.substr(1, close - 1);
                continue;
            }
            const size_t eq = line.find('=');
            if (eq != std::string::npos)
            {
                const std::string k = Trim(line.substr(0, eq));
                const std::string v = Trim(line.substr(eq + 1));
                if (_strnicmp(section.c_str(), "Warrant.", 8) == 0)
                    warrants::ApplyIniLine(std::atoi(section.c_str() + 8), k, v);
                else
                    Apply(section, k, v);
            }
        }

        warrants::EndLoadIni();
        return true;
    }

    bool Save()
    {
        std::string text =
            "; Better Chases+ (C++). Файл читается при старте и по пункту меню Load INI.\r\n"
            "; Записывается только по пункту меню Save INI.\r\n"
            "; Коды клавиш - Virtual-Key (0x11 Ctrl, 0x76 F7), кнопки пада - номера control.\r\n";
        std::string current;
        for (const Option& opt : s_options)
        {
            const std::string section = Section(opt.page);
            if (section != current)
            {
                current = section;
                text += "\r\n[" + section + "]\r\n";
            }
            char line[128];
            if (opt.type == Type::Bool)
                snprintf(line, sizeof(line), "%s=%d\r\n", opt.key, *static_cast<bool*>(opt.ptr) ? 1 : 0);
            else if (opt.type == Type::Key)
                snprintf(line, sizeof(line), "%s=0x%02X\r\n", opt.key, *static_cast<int*>(opt.ptr));
            else
                snprintf(line, sizeof(line), "%s=%d\r\n", opt.key, *static_cast<int*>(opt.ptr));
            text += line;
        }

        text += warrants::SerializeIni();

        // пишем во временный файл и подменяем, чтобы не получить обрезанный ini
        const std::wstring tmp = s_iniPath + L".tmp";
        HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        const bool ok = WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr)
            && written == text.size();
        CloseHandle(f);
        return ok && MoveFileExW(tmp.c_str(), s_iniPath.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    }
}

