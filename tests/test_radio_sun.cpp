// ProsperoRadio - tests for the sun's position.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "radio_sun.hpp"

#include <gtest/gtest.h>

#include <cmath>

using radio::is_morning;
using radio::solar_hour;
using radio::subsolar_point;
using radio::sun_elevation;

namespace
{

// 2024-03-20 03:06 UTC, the March equinox.
constexpr std::int64_t kEquinox = 1710903960;
// 2024-06-20 20:51 UTC, the June solstice.
constexpr std::int64_t kSolstice = 1718916660;
// 2024-06-21 12:00 UTC.
constexpr std::int64_t kJuneNoon = 1718971200;
// 2024-11-03 12:00 UTC: the sun runs about 16 minutes ahead of the clock.
constexpr std::int64_t kNovemberNoon = 1730635200;
// 2024-12-21 12:00 UTC.
constexpr std::int64_t kDecemberNoon = 1734782400;

} // namespace

TEST(RadioSun, DeclinationFollowsTheSeasons)
{
    EXPECT_NEAR(subsolar_point(kEquinox).latitude, 0.0f, 0.1f);
    EXPECT_NEAR(subsolar_point(kSolstice).latitude, 23.44f, 0.05f);
    EXPECT_NEAR(subsolar_point(kDecemberNoon).latitude, -23.44f, 0.05f);
}

TEST(RadioSun, LongitudeFollowsTheClockAndTheEquationOfTime)
{
    // Noon UTC is over Greenwich, give or take the equation of time.
    EXPECT_NEAR(subsolar_point(kJuneNoon).longitude, 0.4f, 0.3f);
    EXPECT_NEAR(subsolar_point(kNovemberNoon).longitude, -4.1f, 0.3f);
    // Six hours later the sun is a quarter of the way round, to the west.
    EXPECT_NEAR(subsolar_point(kJuneNoon + 6 * 3600).longitude, -89.6f, 0.4f);
    // Midnight UTC: over the date line.
    const float midnight = subsolar_point(kJuneNoon + 12 * 3600).longitude;
    EXPECT_GT(std::fabs(midnight), 179.0f);
}

TEST(RadioSun, ElevationIsOverheadUnderTheSunAndBelowOnTheOtherSide)
{
    const radio::SubsolarPoint sun = subsolar_point(kJuneNoon);
    EXPECT_NEAR(sun_elevation(sun, sun.latitude, sun.longitude), 90.0f, 0.01f);
    EXPECT_NEAR(sun_elevation(sun, -sun.latitude, sun.longitude + 180.0f), -90.0f, 0.01f);
    // June: the midnight sun at the North Pole, polar night at the South.
    EXPECT_NEAR(sun_elevation(sun, 90.0f, 0.0f), sun.latitude, 0.01f);
    EXPECT_LT(sun_elevation(sun, -90.0f, 0.0f), 0.0f);
    // A quarter of the way round on the equator, the sun is on the horizon.
    EXPECT_NEAR(sun_elevation(sun, 0.0f, sun.longitude + 90.0f), 0.0f, 0.01f);
}

TEST(RadioSun, TerminatorLatitudeIsWhereTheSunHasThatHeight)
{
    for (const std::int64_t when : {kJuneNoon, kDecemberNoon, kNovemberNoon + 5 * 3600})
    {
        const radio::SubsolarPoint sun = subsolar_point(when);
        const float pole = sun.latitude >= 0.0f ? -90.0f : 90.0f;
        for (float lon = -180.0f; lon < 180.0f; lon += 7.5f)
        {
            for (const float height : {0.0f, -6.0f, -12.0f})
            {
                if (sun_elevation(sun, pole, lon) >= height)
                    continue;
                const float lat = radio::terminator_latitude(sun, lon, height, pole);
                EXPECT_NEAR(sun_elevation(sun, lat, lon), height, 0.05f) << lon;
                // Night towards the dark pole, day the other way.
                const float step = pole < 0.0f ? -1.0f : 1.0f;
                if (std::fabs(lat + step) < 90.0f)
                    EXPECT_LT(sun_elevation(sun, lat + step, lon), height + 0.01f) << lon;
            }
        }
    }
}

TEST(RadioSun, SolarHourAndMorning)
{
    const radio::SubsolarPoint sun = subsolar_point(kJuneNoon);
    EXPECT_NEAR(solar_hour(sun, sun.longitude), 12.0f, 0.001f);
    EXPECT_NEAR(solar_hour(sun, sun.longitude - 60.0f), 8.0f, 0.001f);
    EXPECT_NEAR(solar_hour(sun, sun.longitude + 180.0f), 0.0f, 0.001f);
    EXPECT_TRUE(is_morning(solar_hour(sun, sun.longitude - 60.0f)));
    EXPECT_FALSE(is_morning(solar_hour(sun, sun.longitude)));
    EXPECT_FALSE(is_morning(5.9f));
    EXPECT_TRUE(is_morning(6.0f));
    EXPECT_FALSE(is_morning(10.0f));
}
