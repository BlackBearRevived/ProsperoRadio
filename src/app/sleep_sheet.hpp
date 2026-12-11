// ProsperoRadio - Sleep and wake-up: the sleep timer and the alarm, set in one place.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/session.hpp"
#include "ui/components/form.hpp"
#include "ui/glyphs.hpp"

namespace radio
{

// A panel over everything. Every row applies at once: the sleep timer starts
// when it is chosen, the alarm is armed when it is turned on.
class SleepSheet
{
  public:
    explicit SleepSheet(Session &session);

    void open(ui::Feedback &feedback);
    bool is_open() const
    {
        return open_;
    }
    float shown() const
    {
        return amount_.value;
    }

    // True when it closed.
    bool handle(const InputFrame &input, ui::Feedback &feedback);
    void update(float dt);
    void draw(ui::Canvas &canvas) const;
    int hints(ui::Hint *out, int capacity) const;

  private:
    void build();
    void apply(int row, ui::Feedback &feedback);
    void refresh_texts();

    Session &session_;
    ui::Form form_;
    bool open_ = false;
    bool dirty_ = false;
    float age_ = 0.0f;
    tween::Spring amount_;
};

// The moon of the sleep timer and the bell of the wake-up, drawn with shapes.
void draw_moon(gfx::DrawList &list, float cx, float cy, float radius, Color color, Color behind);
void draw_bell(gfx::DrawList &list, float cx, float cy, float size, Color color);

} // namespace radio
