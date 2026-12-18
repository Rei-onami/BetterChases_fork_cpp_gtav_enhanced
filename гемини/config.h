// config.h - все настройки мода и их описание для INI и меню.
// Чтобы добавить настройку: поле в структуре + одна строка в config.cpp.
#pragma once
#include <string>
#include <vector>

namespace cfg
{
    struct Phase { bool enabled; int length; int wantedLevel; bool pit; bool lethal; bool backup; };
    struct Star  { int groundMin; int groundMax; int airMin; bool pit; bool lethal; };
    struct Crime
    {
        bool enabled; int maxWantedLevel; int witnessThreshold; int wantedLevel;
        bool pit; bool lethal; bool backup; int speed;
    };

    enum CrimeId { GTA, STOLEN, SPEEDING, RECKLESS, ARMED, AIMING, ASSAULT,
                   POLICE_ASSAULT, SHOOTING, MURDER, POLICE_MURDER, CRIME_COUNT };

    enum WantedMode { WANTED_FULL = 0, WANTED_PASSIVE = 1 };

    struct Settings
    {
        // общие и управление
        bool displayHints = true;
        int  menuKey1 = 0x11;        // Ctrl (0 = одна клавиша)
        int  menuKey2 = 0x76;        // F7
        int  padButton1 = 206;       // RB (0 = одна кнопка)
        int  padButton2 = 190;       // крестовина вправо
        int  surrenderKey = 0x45;    // E
        int  surrenderButton = 44;

        struct
        {
            bool enabled = true;
            int  wantedMode = WANTED_FULL;
            bool copsManageTraffic = true;
            bool wreckedCopsStop = true;
            bool noCommandeering = true;
            bool requirePit = true;
            bool requireLethal = true;
            bool allowBust = true;
            bool showHud = true;
            bool showNotifications = true;
            bool showBigMessages = true;
            int  iconX = 0, iconY = 0;
        } chase;

        bool  escalationEnabled = true;
        Phase phase[4] = {
            { true, 30, 0, false, false, true  },
            { true, 30, 0, false, false, true  },
            { true, 30, 0, false, false, true  },
            { true, 30, 3, true,  false, false },
        };

        bool dispatchEnabled = true;
        Star star[5] = {
            {  1, 2,  0, false, false },
            {  2, 3,  0, false, false },
            {  3, 4,  0, false, false },
            {  4, 6,  1, true,  false },
            { -1, 0, -1, true,  true  },
        };

        //        вкл  макс свид звёзд PIT    огонь  подкр скорость
        Crime crime[CRIME_COUNT] = {
            { true, 2, 20, 0, false, false, true,  0  },  // GTA
            { true, 2, 40, 0, false, false, true,  0  },  // Stolen
            { true, 2, 40, 0, false, false, true,  35 },  // Speeding
            { true, 3, 20, 0, false, false, true,  15 },  // Reckless
            { true, 4, 40, 2, false, false, true,  0  },  // Armed
            { true, 4, 40, 3, true,  false, true,  0  },  // Aiming
            { true, 4, 30, 3, true,  false, true,  0  },  // Assault
            { true, 0, 10, 3, true,  false, true,  0  },  // PoliceAssault
            { true, 4, 10, 4, true,  true,  false, 0  },  // Shooting
            { true, 0, 40, 4, true,  true,  true,  0  },  // Murder
            { true, 0, 10, 5, true,  true,  false, 0  },  // PoliceMurder
        };

        struct
        {
            bool enabled = true;
            int  spotSpeed = 100;
            bool rememberChase = true;
            bool showSpottedMeter = true;
            bool showSpottedIndicators = true;
            bool showHud = true;
            bool showNotifications = true;
            bool showBigMessages = true;
            int  iconX = 0, iconY = 0, textX = 0, textY = 0, barX = 0, barY = 0;
            int  length[5] = { 6, 18, 24, 48, 72 };   // игровые часы
        } warrants;

        // перерывы между опросами, мс
        struct
        {
            int padPollMs = 50;
            int wantedMs = 100;
            int pedSnapshotMs = 300;
            int witnessMs = 200;
            int crimesMs = 250;
            int dispatchMs = 500;
            int copScanMs = 150;
            int taserMs = 200;
            int populatedMs = 500;
            int surrenderMs = 100;
            int warrantMs = 250;
        } timing;
    };

    extern Settings o;

    enum class Type { Bool, Int, Key, PadButton, WantedMode };

    struct Option
    {
        std::string page;    // путь в меню ("A/B/C"); он же секция INI ("A.B.C")
        const char* key;     // имя в INI
        const char* label;   // подпись в меню
        Type  type;
        void* ptr;           // bool* или int*
        int   min, max, step;
    };

    const std::vector<Option>& Options();

    void Init(void* hModule);   // путь к ini = рядом с .asi, с тем же именем
    bool Load();                // false, если файла нет
    bool Save();
}
