// ProsperoRadio - Where the sun is: day, night and morning on the world map.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

namespace radio
{

// The point on Earth where the sun is straight overhead, in degrees (north
// and east positive). From the usual low-precision solar formulas (good to
// about a hundredth of a degree this century), which is plenty for a map.
struct SubsolarPoint
{
    float latitude;
    float longitude;
};

SubsolarPoint subsolar_point(std::int64_t unix_seconds);

// How high the sun stands at a place, in degrees: 90 overhead, 0 on the
// horizon, negative below it (-6 civil, -12 nautical twilight).
float sun_elevation(const SubsolarPoint &sun, float latitude, float longitude);

// Along the meridian at `longitude`, the latitude where the sun stands at
// `elevation` degrees, on the side of `dark_pole` (90 or -90) from the sun's
// peak. Call it when the sun is below `elevation` at the dark pole.
float terminator_latitude(const SubsolarPoint &sun, float longitude, float elevation,
                          float dark_pole);

// The sun's time at a longitude, in hours 0..24: 12 when the sun is highest.
// It is not the clock on the wall (time zones and summer time move that), but
// it says whether it is morning there.
float solar_hour(const SubsolarPoint &sun, float longitude);

// Morning: the sun rose a few hours ago (6 to 10 by the sun).
bool is_morning(float solar_hour);

} // namespace radio
