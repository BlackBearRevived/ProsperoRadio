// ProsperoRadio - Song history tests.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "radio_history.hpp"

#include <gtest/gtest.h>

using radio::SongHistory;

TEST(SongHistory, NewestFirstWithoutRepeats)
{
    SongHistory history;
    EXPECT_TRUE(history.add(100, "A - One", "Radio X", "u1", "DE"));
    EXPECT_FALSE(history.add(110, "A - One", "Radio X", "u1", "DE")); // resent
    EXPECT_TRUE(history.add(120, "B - Two", "Radio X", "u1", "DE"));
    EXPECT_TRUE(history.add(130, "A - One", "Radio Y", "u2", "FR")); // another station
    ASSERT_EQ(history.entries().size(), 3U);
    EXPECT_EQ(history.entries()[0].station, "Radio Y");
    EXPECT_EQ(history.entries()[2].title, "A - One");
    // A song comes back after another: it is heard again.
    EXPECT_TRUE(history.add(140, "A - One", "Radio X", "u1", "DE"));
}

TEST(SongHistory, SkipsBlanksAndStationNames)
{
    SongHistory history;
    EXPECT_FALSE(history.add(1, "", "Radio X", "u1", "DE"));
    EXPECT_FALSE(history.add(1, "radio x", "Radio X", "u1", "DE"));
    EXPECT_FALSE(history.add(1, "Unknown", "Radio X", "u1", "DE"));
    EXPECT_TRUE(history.empty());
}

TEST(SongHistory, LikedSongsOutliveTheLimit)
{
    SongHistory history;
    history.add(0, "First - Song", "S", "u", "");
    history.toggle_like(0);
    for (int i = 1; i <= static_cast<int>(SongHistory::kLimit) + 20; ++i)
        history.add(i, "Song " + std::to_string(i), "S", "u", "");
    EXPECT_EQ(history.entries().size(), SongHistory::kLimit);
    EXPECT_EQ(history.entries().back().title, "First - Song");
    EXPECT_TRUE(history.entries().back().liked);
    EXPECT_EQ(history.liked_count(), 1U);
}

TEST(SongHistory, RoundTripsThroughText)
{
    SongHistory history;
    history.add(1765400000, "Daft Punk - One More Time", "FIP", "uuid-1", "FR");
    history.add(1765400300, "Tab\there - Line\nbreak", "Radio\tTab", "uuid-2", "DE");
    history.toggle_like(1);
    SongHistory loaded;
    loaded.parse(history.serialize() + "garbage line\n");
    ASSERT_EQ(loaded.entries().size(), 2U);
    EXPECT_EQ(loaded.entries()[0].title, "Tab here - Line break");
    EXPECT_EQ(loaded.entries()[0].station, "Radio Tab");
    EXPECT_EQ(loaded.entries()[1].time, 1765400000);
    EXPECT_TRUE(loaded.entries()[1].liked);
    EXPECT_EQ(loaded.entries()[1].country, "FR");
    EXPECT_EQ(loaded.find("Daft Punk - One More Time", "uuid-1"), 1);
    EXPECT_EQ(loaded.find("Daft Punk - One More Time", "other"), -1);
}

TEST(SongHistory, SplitsArtistAndTitle)
{
    std::string artist, title;
    radio::split_song("Massive Attack - Teardrop", &artist, &title);
    EXPECT_EQ(artist, "Massive Attack");
    EXPECT_EQ(title, "Teardrop");
    radio::split_song("Jean-Michel Jarre - Oxygène - Part IV", &artist, &title);
    EXPECT_EQ(artist, "Jean-Michel Jarre");
    EXPECT_EQ(title, "Oxygène - Part IV");
    radio::split_song("Station jingle", &artist, &title);
    EXPECT_EQ(artist, "");
    EXPECT_EQ(title, "Station jingle");
}

TEST(SongHistory, SaysHowLongAgo)
{
    EXPECT_EQ(radio::time_ago(1000, 1030), "just now");
    EXPECT_EQ(radio::time_ago(1000, 1000 + 4 * 60), "4 min ago");
    EXPECT_EQ(radio::time_ago(0, 2 * 3600 + 5), "2 h ago");
    EXPECT_EQ(radio::time_ago(0, 86400 + 10), "yesterday");
    EXPECT_EQ(radio::time_ago(0, 5 * 86400), "5 days ago");
    EXPECT_EQ(radio::time_ago(0, 21 * 86400), "3 weeks ago");
    EXPECT_STREQ(radio::time_section(0, 30), "Last hour");
    EXPECT_STREQ(radio::time_section(0, 5 * 3600), "Today");
    EXPECT_STREQ(radio::time_section(0, 3 * 86400), "This week");
    EXPECT_STREQ(radio::time_section(0, 30 * 86400), "Earlier");
}
