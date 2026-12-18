// wanted.h - управление звёздами (режимы Full / Passive).
#pragma once

namespace wanted
{
    void Update();                // каждый кадр; сам пропускает время между проверками
    void Set(int level);          // этим пользуются остальные модули
    void SetMax(int level);
    int  Level();                 // в Full - уровень, который держит мод
}
