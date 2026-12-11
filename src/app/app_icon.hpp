// ProsperoRadio - The app's icon, uploaded for the header and Settings.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/save_file.hpp"
#include "gfx/gl_batch.hpp"

#include <cstdint>
#include <cstring>
#include <string>

namespace radio
{

// Reads the icon the build wrote (tools/app-icon.py: "RGBA", width and
// height as little-endian u32, then the pixels) and uploads it. 0 when the
// file is missing or not what it should be.
inline std::uint32_t load_app_icon(hui::gfx::GlBatch &batch, const std::string &path)
{
    std::string data;
    if (!hui::save::read_file(path, &data, 1U << 20) || data.size() < 12 ||
        std::memcmp(data.data(), "RGBA", 4) != 0)
        return 0;
    const auto u32 = [&](std::size_t at)
    {
        const auto *p = reinterpret_cast<const unsigned char *>(data.data() + at);
        return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
               static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
    };
    const std::uint32_t width = u32(4);
    const std::uint32_t height = u32(8);
    if (width == 0 || height == 0 || width > 1024 || height > 1024 ||
        data.size() != 12 + static_cast<std::size_t>(width) * height * 4)
        return 0;
    return batch.create_texture(static_cast<int>(width), static_cast<int>(height),
                                reinterpret_cast<const std::uint8_t *>(data.data() + 12));
}

} // namespace radio
