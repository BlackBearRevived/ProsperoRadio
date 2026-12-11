// ProsperoRadio - Live rewind: the last minutes of a station, kept as it plays.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "radio_timeshift.hpp"

#include <algorithm>
#include <cstring>

namespace radio
{

void Timeshift::attach(std::int16_t *storage, std::size_t capacity)
{
    storage_ = storage;
    capacity_ = storage != nullptr ? capacity : 0U;
    reset();
}

void Timeshift::reset()
{
    head_ = 0;
    cursor_ = 0;
}

std::size_t Timeshift::stored() const
{
    return static_cast<std::size_t>(std::min<std::uint64_t>(head_, capacity_));
}

void Timeshift::write(const std::int16_t *frames, std::size_t count)
{
    if (capacity_ == 0U || count == 0U)
        return;
    // More than the ring holds: only the newest part can stay.
    if (count > capacity_)
    {
        frames += (count - capacity_) * 2U;
        head_ += count - capacity_;
        count = capacity_;
    }
    std::size_t at = static_cast<std::size_t>(head_ % capacity_);
    while (count > 0U)
    {
        const std::size_t run = std::min(count, capacity_ - at);
        std::memcpy(storage_ + at * 2U, frames, run * 2U * sizeof(std::int16_t));
        frames += run * 2U;
        count -= run;
        head_ += run;
        at = 0;
    }
    cursor_ = std::max(cursor_, tail());
}

std::size_t Timeshift::read(std::int16_t *out, std::size_t count)
{
    const std::size_t taken = std::min(count, behind());
    std::size_t left = taken;
    while (left > 0U)
    {
        const std::size_t at = static_cast<std::size_t>(cursor_ % capacity_);
        const std::size_t run = std::min(left, capacity_ - at);
        std::memcpy(out, storage_ + at * 2U, run * 2U * sizeof(std::int16_t));
        out += run * 2U;
        left -= run;
        cursor_ += run;
    }
    return taken;
}

std::size_t Timeshift::copy(std::size_t end_behind, std::size_t count, std::int16_t *out) const
{
    if (capacity_ == 0U || end_behind >= stored())
        return 0U;
    const std::uint64_t end = head_ - end_behind;
    const std::uint64_t start = std::max<std::uint64_t>(tail(), end >= count ? end - count : 0U);
    std::uint64_t at = start;
    while (at < end)
    {
        const std::size_t slot = static_cast<std::size_t>(at % capacity_);
        const std::size_t run =
            static_cast<std::size_t>(std::min<std::uint64_t>(end - at, capacity_ - slot));
        std::memcpy(out, storage_ + slot * 2U, run * 2U * sizeof(std::int16_t));
        out += run * 2U;
        at += run;
    }
    return static_cast<std::size_t>(end - start);
}

void Timeshift::seek(long long frames)
{
    const long long target = static_cast<long long>(cursor_) + frames;
    const long long lowest = static_cast<long long>(tail());
    cursor_ = static_cast<std::uint64_t>(std::clamp(target, lowest, static_cast<long long>(head_)));
}

void Timeshift::go_live()
{
    cursor_ = head_;
}

namespace
{

void put16(std::uint8_t *at, std::uint16_t value)
{
    at[0] = static_cast<std::uint8_t>(value);
    at[1] = static_cast<std::uint8_t>(value >> 8);
}

void put32(std::uint8_t *at, std::uint32_t value)
{
    put16(at, static_cast<std::uint16_t>(value));
    put16(at + 2, static_cast<std::uint16_t>(value >> 16));
}

} // namespace

void wav_header(std::uint8_t out[44], std::uint32_t frames, std::uint32_t rate,
                std::uint16_t channels)
{
    const std::uint32_t block = channels * 2U;
    const std::uint32_t data = frames * block;
    std::memcpy(out, "RIFF", 4);
    put32(out + 4, 36U + data);
    std::memcpy(out + 8, "WAVEfmt ", 8);
    put32(out + 16, 16U);
    put16(out + 20, 1U); // PCM
    put16(out + 22, channels);
    put32(out + 24, rate);
    put32(out + 28, rate * block);
    put16(out + 32, static_cast<std::uint16_t>(block));
    put16(out + 34, 16U);
    std::memcpy(out + 36, "data", 4);
    put32(out + 40, data);
}

} // namespace radio
