// config.h - все настройки мода и их описание для INI и меню.
// Чтобы добавить настройку: поле в структуре + одна строка в config.cpp.
#pragma once
#include <string>
#include <vector>

namespace cfg
{
    struct Phase { bool enabled; int length; int wantedLevel; bool pit; bool lethal; bool backup; };
    struct Star { int groundMin; int groundMax; int airMin; bool pit; bool lethal; };
    struct Crime
    {
        bool enabled; int maxWantedLevel; int witnessThreshold; int wantedLevel;
        bool pit; bool lethal; bool backup; int speed;
    };

    enum CrimeId {
        GTA, STOLEN, SPEEDING, RECKLESS, ARMED, AIMING, ASSAULT,
        POLICE_ASSAULT, SHOOTING, MURDER, POLICE_MURDER, CRIME_COUNT
    };

    enum WantedMode { WANTED_FULL = 0, WANTED_PASSIVE = 1 };

    struct Settings
    {
        // общие и управление
        bool displayHints = true;
        int  notifyBgOpacity = 60;   // прозрачность фона уведомлений и подсказок, % (0..100)
        int  menuKey1 = 0x11;        // Ctrl (0 = одна клавиша)
        int  menuKey2 = 0x76;        // F7
        int  padButton1 = 206;       // RB (0 = одна кнопка)
        int  padButton2 = 190;       // крестовина вправо
        int  surrenderKey = 0x45;    // E
        int  surrenderButton = 44;
        bool debugWitnesses = false;

        struct
        {
            bool enabled = true;
            int  wantedMode = WANTED_FULL;
            bool copsManageTraffic = true;
            bool wreckedCopsStop = true;
            bool noCommandeering = true;
            bool copsCanOffroad = true;
            bool copsCanOffroadFull = true;      // флаг 4194304 (прямо без дорог), когда игрок уехал в поле/пустыню
            int  offroadNodeDist = 38;           // дистанция от ближайшей дороги до игрока (м), чтобы считать бездорожьем
            int  activeCopRadiusOffRoad = 200;   // радиус копов (м), получающих флаг 4194304 на бездорожье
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
            { true, 30, 0, false, false, true },
            { true, 30, 0, false, false, true },
            { true, 30, 0, false, false, true },
            { true, 30, 3, true,  false, false },
        };

        bool dispatchEnabled = true;
        bool ignoreDistantCops = true;     // не учитывать далёких копов в лимите диспетчера
        int  activeCopRadius = 180;        // радиус активных экипажей в погоне, м
        Star star[5] = {
            { 1, 2,  0, false, false },
            { 2, 3,  0, false, false },
            { 3, 4,  0, false, false },
            { 4, 6,  1, true,  false },
            { -1, 0, -1, true,  true },
        };

        //        вкл  макс свид звёзд PIT    огонь  подкр скорость
        Crime crime[CRIME_COUNT] = {
            { true, 2, 20, 0, false, false, true,  0 },  // GTA
            { true, 2, 40, 0, false, false, true,  0 },  // Stolen
            { true, 2, 40, 0, false, false, true,  35 },  // Speeding
            { true, 3, 20, 0, false, false, true,  15 },  // Reckless
            { true, 4, 40, 2, false, false, true,  0 },  // Armed
            { true, 4, 40, 3, true,  false, true,  0 },  // Aiming
            { true, 4, 30, 3, true,  false, true,  0 },  // Assault
            { true, 0, 10, 3, true,  false, true,  0 },  // PoliceAssault
            { true, 4, 10, 4, true,  true,  false, 0 },  // Shooting
            { true, 0, 40, 4, true,  true,  true,  0 },  // Murder
            { true, 0, 10, 5, true,  true,  false, 0 },  // PoliceMurder
        };

        struct
        {
            bool enabled = true;
            int  spotSpeed = 100;
            int  expirationMinMatch = 25;        // снижение бдительность в конце срока ордера, % (100 = без остывания) (по умолчанию25: к концу срока ордера бдительность падает до 25%)
            int  warrantNoticeSec = 240;     // как часто напоминать об истечении ордера, сек (240 = 4 мин)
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
            int witnessMs = 250;          // шаг расчёта накопления/остывания шкалы
            int witnessTrackMs = 500;     // "моргание" луча ведущего копа (когда игрок на виду)
            int witnessSearchMs = 350;    // интервал луча в режиме поиска (когда игрок спрятался)
            int copStateMs = 500;         // как часто обновлять ближних копов (< CopLodDist)
            int copFarStateMs = 1500;     // как часто обновлять дальних копов (> CopLodDist)
            int copLodDist = 80;          // дистанция разделения ближних/дальних копов, м
            int copsPerFrame = 2;         // сколько копов обновлять за кадр
            int crimePedsPerTick = 16;    // ближних педов на проверку урона/убийств за опрос
            int crimesMs = 250;
            int dispatchMs = 500;
            int offroadCheckMs = 1000;           // интервал проверки "игрок далеко от дорог", мс
            int copScanMs = 150;
            int drivingTacticsMs = 35;    // интервал притормаживания копов (PIT / трафик), мс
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
