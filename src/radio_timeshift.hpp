// ProsperoRadio - Live rewind: the last minutes of a station, kept as it plays.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>

namespace radio
{

// A ring of interleaved stereo 16-bit frames at the output rate. What the
// station sends is written at the live edge; what is heard is read at a
// cursor that sits on the edge, or behind it after a pause or a rewind. The
// oldest frames give way to new ones, and a cursor they pass is carried
// along. It holds no lock and allocates nothing: the caller owns both.
class Timeshift
{
  public:
    // `storage` holds `capacity` frames (two int16 each).
    void attach(std::int16_t *storage, std::size_t capacity);
    void reset();

    void write(const std::int16_t *frames, std::size_t count);
    // Reads up to `count` frames at the cursor and moves it on. Returns how
    // many there were: fewer when the cursor reaches the live edge.
    std::size_t read(std::int16_t *out, std::size_t count);
    // Copies `count` frames that end `end_behind` frames before the live
    // edge, oldest first, without moving the cursor. Returns how many it
    // copied: fewer when the ring holds less.
    std::size_t copy(std::size_t end_behind, std::size_t count, std::int16_t *out) const;

    // Moves the cursor: forward toward the live edge for a positive count.
    void seek(long long frames);
    void go_live();

    std::size_t capacity() const
    {
        return capacity_;
    }
    std::size_t stored() const;
    std::size_t behind() const
    {
        return static_cast<std::size_t>(head_ - cursor_);
    }
    bool live() const
    {
        return cursor_ == head_;
    }

  private:
    std::uint64_t tail() const
    {
        return head_ - stored();
    }

    std::int16_t *storage_ = nullptr;
    std::size_t capacity_ = 0;
    std::uint64_t head_ = 0;   // frames written since the reset
    std::uint64_t cursor_ = 0; // the next frame to be heard
};

// A canonical 44-byte WAV header for `frames` of 16-bit PCM.
void wav_header(std::uint8_t out[44], std::uint32_t frames, std::uint32_t rate,
                std::uint16_t channels);

} // namespace radio
