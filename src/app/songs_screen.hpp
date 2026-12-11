// ProsperoRadio - Song history: what the stations played, and the songs liked.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/catalog.hpp"
#include "app/session.hpp"
#include "ui/components/list.hpp"
#include "ui/glyphs.hpp"

#include <vector>

namespace radio
{

// A full screen over everything: the songs heard, newest first and grouped
// by when, at the left; the focused one large at the right. Cross plays its
// station again, Triangle likes it, Square shows only the liked ones.
class SongsScreen
{
  public:
    enum class Result : std::uint8_t
    {
        none,
        close,
        played, // a station started: the app may show Now Playing
    };

    explicit SongsScreen(Session &session);

    void open(ui::Feedback &feedback);
    bool is_open() const
    {
        return open_;
    }
    float shown() const
    {
        return amount_.value;
    }

    Result handle(const InputFrame &input, ui::Feedback &feedback);
    void update(float dt);
    void draw(ui::Canvas &canvas) const;
    int hints(ui::Hint *out, int capacity) const;

  private:
    void rebuild();
    // The history entry the list's focus is on, or -1 on a section title.
    int focused_entry() const;
    bool play_again(std::size_t entry, ui::Feedback &feedback);
    void draw_detail(ui::Canvas &canvas, const Rect &box) const;

    Session &session_;
    ui::ListView list_;
    Catalog again_; // a search for the focused song's station
    bool open_ = false;
    bool liked_only_ = false;
    unsigned built_revision_ = ~0U;
    float age_ = 0.0f;
    std::int64_t now_ = 0;
    tween::Spring amount_;
    tween::Timer swap_; // the detail panel changes song
    int shown_entry_ = -1;
};

} // namespace radio
