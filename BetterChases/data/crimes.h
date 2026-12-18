// crimes.h - нарушения во время погони.
#pragma once
#include "report.h"

namespace crimes
{
    void Frame();              // каждый кадр во время погони: ловит выстрел
    void Check(Report& r);     // раз в CrimesMs
    void Reset();
}
