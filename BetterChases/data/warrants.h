// warrants.h - система ордеров на арест: запоминание внешности и транспорта,
// поиск копами без звёзд, шкала обнаружения, маркеры и сохранение в INI.
#pragma once
#include "chase.h"
#include "../inc/natives.h"
#include <string>
#include <vector>

namespace warrants
{
    struct VehicleDesc
    {
        std::string plate;
        int primaryColor = 0;
        int secondaryColor = 0;
    };

    struct PedDesc
    {
        int beardStyle = 0, beardColor = 0;
        int hairStyle = 0, hairColor = 0;
        int shirtStyle = 0, shirtColor = 0;
        int pantStyle = 0, pantColor = 0;
        int handStyle = 0, handColor = 0;
        int footStyle = 0, footColor = 0;
        int accessoryStyle = 0, accessoryColor = 0;
        int accessory2Style = 0, accessory2Color = 0;
        int hatExtraStyle = -1, hatExtraColor = -1;
        int faceExtraStyle = -1, faceExtraColor = -1;
        int earExtraStyle = -1, earExtraColor = -1;
    };

    struct Warrant
    {
        int         wantedLevel = 0;
        long long   issueMinutes = 0;   // игровое время выдачи в минутах
        int         checkTimeMs = 0;    // время последнего уведомления об истечении
        Vector3     lastKnown{};
        Hash        pedHash = 0;
        Hash        vehicleHash = 0;
        VehicleDesc vehicle;
        PedDesc     ped;
        chase::Record chase;
    };

    void Update();          // каждый кадр в ScriptMain (после tactics::Update())
    void DrawMarkers();     // отрисовка маркеров над копами, присматривающимися к игроку

    // Команды для отладки и ручного управления в меню
    void IssuePlayerWarrant();
    void ClearAll();

    // Сериализация в общий INI файл мода (вызывается из config.cpp)
    std::string SerializeIni();
    void        BeginLoadIni();
    void        ApplyIniLine(int index, const std::string& key, const std::string& value);
    void        EndLoadIni();
}

