// ProsperoRadio - The bedside screens: a dim clock while you fall asleep, a sunrise to wake.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/session.hpp"
#include "ui/glyphs.hpp"

namespace radio
{

// Two screens over everything else:
// - while a sleep timer runs (or after it stopped the radio) and nothing has
//   been pressed for a while, the screen sinks to a dim clock; any press
//   brings the app back and does nothing else;
// - when the wake-up rings, a sunrise with the time and the station:
//   Cross "I'm up", Square snoozes nine minutes.
class Bedside
{
  public:
    static constexpr float kDimAfter = 15.0f; // seconds without a press
    static constexpr int kSnoozeMinutes = 9;

    explicit Bedside(Session &session);

    // True when one of its screens took the input.
    bool handle(const InputFrame &input, ui::Feedback &feedback);
    void update(float dt);
    void draw(ui::Canvas &canvas) const;
    int hints(ui::Hint *out, int capacity) const;
    bool waking() const
    {
        return session_.ringing;
    }
    bool dimmed() const
    {
        return dim_.target > 0.5f;
    }

  private:
    void draw_dim(ui::Canvas &canvas, float amount) const;
    void draw_wake(ui::Canvas &canvas, float amount) const;

    Session &session_;
    float idle_ = 0.0f;
    float age_ = 0.0f;
    tween::Spring dim_;
    tween::Spring wake_;
};

} // namespace radio
