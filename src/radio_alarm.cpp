// ProsperoRadio - The sleep timer's fade and the wake-up's time.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "radio_alarm.hpp"

#include <algorithm>
#include <cstdio>

namespace radio
{

namespace
{

constexpr std::int64_t kDay = 86400;

std::int64_t floor_mod(std::int64_t value, std::int64_t divisor)
{
    const std::int64_t rest = value % divisor;
    return rest < 0 ? rest + divisor : rest;
}

} // namespace

float sleep_gain(float seconds_left, float fade_seconds)
{
    if (seconds_left <= 0.0f)
        return 0.0f;
    if (fade_seconds <= 0.0f || seconds_left >= fade_seconds)
        return 1.0f;
    // Loudness follows roughly the cube of the gain: a cubic fade sounds as
    // if it falls at an even pace instead of all at the end.
    const float t = seconds_left / fade_seconds;
    return t * t * t;
}

float wake_gain(float seconds_since, float ramp_seconds)
{
    constexpr float kMurmur = 0.06f;
    if (ramp_seconds <= 0.0f || seconds_since >= ramp_seconds)
        return 1.0f;
    const float t = std::max(0.0f, seconds_since) / ramp_seconds;
    return kMurmur + (1.0f - kMurmur) * t * t;
}

void wall_clock(std::int64_t utc, int offset_minutes, int *hour, int *minute)
{
    const std::int64_t day = floor_mod(utc + static_cast<std::int64_t>(offset_minutes) * 60, kDay);
    *hour = static_cast<int>(day / 3600);
    *minute = static_cast<int>(day / 60 % 60);
}

std::int64_t next_alarm(std::int64_t now_utc, int offset_minutes, int hour, int minute)
{
    const std::int64_t offset = static_cast<std::int64_t>(offset_minutes) * 60;
    const std::int64_t local = now_utc + offset;
    const std::int64_t midnight = local - floor_mod(local, kDay);
    std::int64_t at = midnight + static_cast<std::int64_t>(std::clamp(hour, 0, 23)) * 3600 +
                      static_cast<std::int64_t>(std::clamp(minute, 0, 59)) * 60;
    if (at <= local)
        at += kDay;
    return at - offset;
}

std::string wait_text(std::int64_t seconds)
{
    if (seconds < 60)
        return "under a minute";
    const std::int64_t minutes = (seconds + 59) / 60; // a wait is rounded up
    char text[32];
    if (minutes < 60)
        std::snprintf(text, sizeof(text), "%lld min", static_cast<long long>(minutes));
    else
        std::snprintf(text, sizeof(text), "%lld h %02lld min", static_cast<long long>(minutes / 60),
                      static_cast<long long>(minutes % 60));
    return text;
}

} // namespace radio
