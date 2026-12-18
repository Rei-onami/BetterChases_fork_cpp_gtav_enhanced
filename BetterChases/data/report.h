// report.h - что накопилось за один опрос погони: идёт в одно сообщение.
#pragma once
#include <string>

struct Report
{
    std::string title, text;
    int  current = 0;       // звёзды на начало опроса
    int  wanted = 0;        // до скольких поднять
    int  backup = 0;        // сколько наземных экипажей добавить
    bool pit = false;       // разрешить таран
    bool lethal = false;    // разрешить огонь
};
