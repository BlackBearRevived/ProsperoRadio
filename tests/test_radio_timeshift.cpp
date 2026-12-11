// ProsperoRadio - Live rewind ring tests.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "radio_timeshift.hpp"

#include <gtest/gtest.h>

#include <cstring>
#include <vector>

namespace
{

// Frame n is (n, -n), so what comes out says where it came from.
std::vector<std::int16_t> frames(int first, int count)
{
    std::vector<std::int16_t> out;
    for (int i = 0; i < count; ++i)
    {
        out.push_back(static_cast<std::int16_t>(first + i));
        out.push_back(static_cast<std::int16_t>(-(first + i)));
    }
    return out;
}

struct Ring
{
    explicit Ring(std::size_t capacity) : storage(capacity * 2U)
    {
        shift.attach(storage.data(), capacity);
    }
    std::vector<std::int16_t> storage;
    radio::Timeshift shift;
};

} // namespace

TEST(Timeshift, LiveCursorFollowsTheEdge)
{
    Ring ring(8);
    const auto in = frames(0, 5);
    ring.shift.write(in.data(), 5);
    EXPECT_EQ(ring.shift.stored(), 5U);
    EXPECT_EQ(ring.shift.behind(), 5U);
    std::int16_t out[10];
    EXPECT_EQ(ring.shift.read(out, 5), 5U);
    EXPECT_TRUE(ring.shift.live());
    EXPECT_EQ(out[8], 4);
    EXPECT_EQ(ring.shift.read(out, 1), 0U);
}

TEST(Timeshift, RewindReplaysAcrossTheWrap)
{
    Ring ring(8);
    auto in = frames(0, 6);
    ring.shift.write(in.data(), 6);
    ring.shift.go_live();
    in = frames(6, 6); // wraps: frames 4..11 stay
    ring.shift.write(in.data(), 6);
    EXPECT_EQ(ring.shift.stored(), 8U);
    ring.shift.go_live();
    ring.shift.seek(-100); // clamps to the oldest frame kept
    EXPECT_EQ(ring.shift.behind(), 8U);
    std::int16_t out[16];
    ASSERT_EQ(ring.shift.read(out, 8), 8U);
    for (int i = 0; i < 8; ++i)
    {
        EXPECT_EQ(out[i * 2], 4 + i);
        EXPECT_EQ(out[i * 2 + 1], -(4 + i));
    }
}

TEST(Timeshift, APausedCursorIsCarriedByTheOldestFrame)
{
    Ring ring(4);
    auto in = frames(0, 2);
    ring.shift.write(in.data(), 2); // the cursor waits at frame 0
    in = frames(2, 5);
    ring.shift.write(in.data(), 5); // frames 3..6 remain
    EXPECT_EQ(ring.shift.behind(), 4U);
    std::int16_t out[2];
    ASSERT_EQ(ring.shift.read(out, 1), 1U);
    EXPECT_EQ(out[0], 3);
}

TEST(Timeshift, AWriteLargerThanTheRingKeepsTheNewest)
{
    Ring ring(3);
    const auto in = frames(0, 10);
    ring.shift.write(in.data(), 10);
    EXPECT_EQ(ring.shift.stored(), 3U);
    std::int16_t out[6];
    ASSERT_EQ(ring.shift.read(out, 3), 3U);
    EXPECT_EQ(out[0], 7);
    EXPECT_EQ(out[4], 9);
}

TEST(Timeshift, SeekForwardStopsAtLive)
{
    Ring ring(16);
    const auto in = frames(0, 10);
    ring.shift.write(in.data(), 10);
    ring.shift.seek(4);
    EXPECT_EQ(ring.shift.behind(), 6U);
    ring.shift.seek(100);
    EXPECT_TRUE(ring.shift.live());
}

TEST(Timeshift, CopyTakesWhatEndsBehindTheEdge)
{
    Ring ring(8);
    const auto in = frames(0, 12); // frames 4..11 remain
    ring.shift.write(in.data(), 12);
    std::int16_t out[16];
    // The 3 frames that end 2 before the edge: 7, 8, 9.
    ASSERT_EQ(ring.shift.copy(2, 3, out), 3U);
    EXPECT_EQ(out[0], 7);
    EXPECT_EQ(out[4], 9);
    // Asking for more than is kept gives what there is.
    EXPECT_EQ(ring.shift.copy(0, 20, out), 8U);
    EXPECT_EQ(out[0], 4);
    EXPECT_EQ(ring.shift.copy(8, 1, out), 0U);
}

TEST(Timeshift, NoStorageMeansNoRewind)
{
    radio::Timeshift shift;
    shift.attach(nullptr, 100);
    const auto in = frames(0, 4);
    shift.write(in.data(), 4);
    EXPECT_EQ(shift.stored(), 0U);
    EXPECT_TRUE(shift.live());
}

TEST(Timeshift, WavHeaderDescribesStereoPcm)
{
    std::uint8_t header[44];
    radio::wav_header(header, 48000, 48000, 2);
    EXPECT_EQ(std::memcmp(header, "RIFF", 4), 0);
    EXPECT_EQ(std::memcmp(header + 8, "WAVEfmt ", 8), 0);
    EXPECT_EQ(header[22], 2);
    const std::uint32_t data = header[40] | header[41] << 8 | header[42] << 16 |
                               static_cast<std::uint32_t>(header[43]) << 24;
    EXPECT_EQ(data, 48000U * 4U);
    const std::uint32_t rate = header[24] | header[25] << 8 | header[26] << 16;
    EXPECT_EQ(rate, 48000U);
}
