// ProsperoRadio - Where the sun is: day, night and morning on the world map.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "radio_sun.hpp"

#include <algorithm>
#include <cmath>

namespace radio
{

namespace
{

constexpr double kPi = 3.14159265358979323846;
constexpr double kRad = kPi / 180.0;

double wrap180(double degrees)
{
    degrees = std::fmod(degrees + 180.0, 360.0);
    if (degrees < 0.0)
        degrees += 360.0;
    return degrees - 180.0;
}

} // namespace

SubsolarPoint subsolar_point(std::int64_t unix_seconds)
{
    // Days from J2000.0 (2000-01-01 12:00 UTC).
    const double d = static_cast<double>(unix_seconds) / 86400.0 - 10957.5;
    const double g = (357.529 + 0.98560028 * d) * kRad; // mean anomaly
    const double q = 280.459 + 0.98564736 * d;          // mean longitude, degrees
    const double ecliptic = (q + 1.915 * std::sin(g) + 0.020 * std::sin(2.0 * g)) * kRad;
    const double tilt = (23.439 - 0.00000036 * d) * kRad; // obliquity
    const double declination = std::asin(std::sin(tilt) * std::sin(ecliptic));
    const double ascension =
        std::atan2(std::cos(tilt) * std::sin(ecliptic), std::cos(ecliptic)) / kRad;
    // The equation of time: how far the sun runs ahead of the clock.
    const double ahead = wrap180(q - ascension);
    double day = std::fmod(static_cast<double>(unix_seconds), 86400.0);
    if (day < 0.0)
        day += 86400.0;
    const double utc_hours = day / 3600.0;
    SubsolarPoint sun;
    sun.latitude = static_cast<float>(declination / kRad);
    sun.longitude = static_cast<float>(wrap180(-15.0 * (utc_hours - 12.0) - ahead));
    return sun;
}

float sun_elevation(const SubsolarPoint &sun, float latitude, float longitude)
{
    const double lat = latitude * kRad;
    const double dec = sun.latitude * kRad;
    const double hour = (static_cast<double>(longitude) - sun.longitude) * kRad;
    const double s = std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec) * std::cos(hour);
    return static_cast<float>(std::asin(std::clamp(s, -1.0, 1.0)) / kRad);
}

float terminator_latitude(const SubsolarPoint &sun, float longitude, float elevation,
                          float dark_pole)
{
    // sin(height) = A sin(lat) + B cos(lat) = R sin(lat + a): solved for lat.
    const double dec = sun.latitude * kRad;
    const double hour = (static_cast<double>(longitude) - sun.longitude) * kRad;
    const double a = std::sin(dec);
    const double b = std::cos(dec) * std::cos(hour);
    const double r = std::hypot(a, b);
    if (r < 1e-9)
        return dark_pole;
    const double phase = std::atan2(b, a);
    const double s = std::asin(std::clamp(std::sin(elevation * kRad) / r, -1.0, 1.0));
    const double pole = dark_pole * kRad;
    double best = pole;
    double best_gap = 1e9;
    for (const double root : {s - phase, kPi - s - phase})
    {
        const double lat = wrap180(root / kRad) * kRad;
        if (std::fabs(lat) > kPi / 2.0 + 1e-9)
            continue;
        // Of the crossings, the one nearest the dark pole.
        const double gap = std::fabs(lat - pole);
        if (gap < best_gap)
        {
            best_gap = gap;
            best = lat;
        }
    }
    return static_cast<float>(best / kRad);
}

float solar_hour(const SubsolarPoint &sun, float longitude)
{
    double hour = 12.0 + wrap180(static_cast<double>(longitude) - sun.longitude) / 15.0;
    if (hour >= 24.0)
        hour -= 24.0;
    return static_cast<float>(hour);
}

bool is_morning(float solar_hour)
{
    return solar_hour >= 6.0f && solar_hour < 10.0f;
}

} // namespace radio
