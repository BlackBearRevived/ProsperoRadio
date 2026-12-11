// ProsperoRadio - The console's clock: UTC, and the wall clock's offset from it.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/platform.hpp"

#include <ctime>

extern "C" int sceSystemServiceParamGetInt(int parameter, int *value);

namespace
{

// System settings > Date and Time: the time zone (minutes from UTC) and
// whether summer time is on.
constexpr int kParamTimeZone = 4;
constexpr int kParamSummerTime = 5;

} // namespace

std::int64_t radio_clock_utc()
{
    return static_cast<std::int64_t>(std::time(nullptr));
}

bool radio_clock_offset(int *minutes)
{
    int zone = 0;
    if (sceSystemServiceParamGetInt(kParamTimeZone, &zone) != 0 || zone < -14 * 60 ||
        zone > 14 * 60)
        return false;
    int summer = 0;
    if (sceSystemServiceParamGetInt(kParamSummerTime, &summer) != 0)
        summer = 0;
    *minutes = zone + (summer != 0 ? 60 : 0);
    return true;
}
