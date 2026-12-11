// ProsperoRadio - The sleep timer's fade and the wake-up's time.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string>

namespace radio
{

// The volume while a sleep timer runs out, 0..1: full until the fade begins,
// then down to silence along a curve the ear hears as even.
float sleep_gain(float seconds_left, float fade_seconds);

// The volume as a wake-up brings a station in, 0..1: from a murmur to full
// over `ramp_seconds`.
float wake_gain(float seconds_since, float ramp_seconds);

// The wall clock at a moment (seconds since 1970, UTC), `offset_minutes`
// from UTC.
void wall_clock(std::int64_t utc, int offset_minutes, int *hour, int *minute);

// The first moment after `now_utc` when that wall clock reads hour:minute.
std::int64_t next_alarm(std::int64_t now_utc, int offset_minutes, int hour, int minute);

// A wait in words: "under a minute", "45 min", "7 h 05 min".
std::string wait_text(std::int64_t seconds);

} // namespace radio
