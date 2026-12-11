// ProsperoRadio - tests for the sleep timer and the wake-up.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "radio_alarm.hpp"

#include <gtest/gtest.h>

namespace
{

// 2026-12-10 22:30:00 UTC.
constexpr std::int64_t kEvening = 1796941800;

} // namespace

TEST(RadioAlarm, SleepGainHoldsThenFadesToSilence)
{
    EXPECT_FLOAT_EQ(radio::sleep_gain(1200.0f, 300.0f), 1.0f);
    EXPECT_FLOAT_EQ(radio::sleep_gain(300.0f, 300.0f), 1.0f);
    EXPECT_NEAR(radio::sleep_gain(150.0f, 300.0f), 0.125f, 1e-6f);
    EXPECT_FLOAT_EQ(radio::sleep_gain(0.0f, 300.0f), 0.0f);
    EXPECT_FLOAT_EQ(radio::sleep_gain(-3.0f, 300.0f), 0.0f);
    // Always falling.
    float last = 1.0f;
    for (float left = 300.0f; left >= 0.0f; left -= 10.0f)
    {
        const float gain = radio::sleep_gain(left, 300.0f);
        EXPECT_LE(gain, last);
        last = gain;
    }
}

TEST(RadioAlarm, WakeGainRisesFromAMurmur)
{
    EXPECT_NEAR(radio::wake_gain(0.0f, 60.0f), 0.06f, 1e-6f);
    EXPECT_GT(radio::wake_gain(30.0f, 60.0f), radio::wake_gain(10.0f, 60.0f));
    EXPECT_FLOAT_EQ(radio::wake_gain(60.0f, 60.0f), 1.0f);
    EXPECT_FLOAT_EQ(radio::wake_gain(500.0f, 60.0f), 1.0f);
}

TEST(RadioAlarm, WallClockFollowsTheOffset)
{
    int hour = -1;
    int minute = -1;
    radio::wall_clock(kEvening, 0, &hour, &minute);
    EXPECT_EQ(hour, 22);
    EXPECT_EQ(minute, 30);
    radio::wall_clock(kEvening, 60, &hour, &minute); // Rome in winter
    EXPECT_EQ(hour, 23);
    radio::wall_clock(kEvening, 120, &hour, &minute); // past midnight
    EXPECT_EQ(hour, 0);
    EXPECT_EQ(minute, 30);
    radio::wall_clock(kEvening, -180, &hour, &minute); // Sao Paulo
    EXPECT_EQ(hour, 19);
    radio::wall_clock(kEvening, 330, &hour, &minute); // India, half an hour
    EXPECT_EQ(hour, 4);
    EXPECT_EQ(minute, 0);
}

TEST(RadioAlarm, NextAlarmIsTheNextTimeTheClockReadsIt)
{
    // 22:30 UTC: 07:00 is tomorrow, 8 h 30 min away.
    EXPECT_EQ(radio::next_alarm(kEvening, 0, 7, 0) - kEvening, 8 * 3600 + 30 * 60);
    // 23:00 is later today.
    EXPECT_EQ(radio::next_alarm(kEvening, 0, 23, 0) - kEvening, 30 * 60);
    // The very minute it is now: tomorrow, not now.
    EXPECT_EQ(radio::next_alarm(kEvening, 0, 22, 30) - kEvening, 24 * 3600);
    // In Rome (23:30 there), 07:00 is 7 h 30 min away.
    EXPECT_EQ(radio::next_alarm(kEvening, 60, 7, 0) - kEvening, 7 * 3600 + 30 * 60);
    // Past local midnight (00:30 at +2 h), 07:00 is the same local day.
    EXPECT_EQ(radio::next_alarm(kEvening, 120, 7, 0) - kEvening, 6 * 3600 + 30 * 60);
    // West of Greenwich (19:30 at -3 h), 21:00 is tonight.
    EXPECT_EQ(radio::next_alarm(kEvening, -180, 21, 0) - kEvening, 90 * 60);
}

TEST(RadioAlarm, WaitText)
{
    EXPECT_EQ(radio::wait_text(20), "under a minute");
    EXPECT_EQ(radio::wait_text(60), "1 min");
    EXPECT_EQ(radio::wait_text(61), "2 min");
    EXPECT_EQ(radio::wait_text(45 * 60), "45 min");
    EXPECT_EQ(radio::wait_text(7 * 3600 + 5 * 60), "7 h 05 min");
}
