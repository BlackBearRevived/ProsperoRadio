// ProsperoRadio - The bedside screens: a dim clock while you fall asleep, a sunrise to wake.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/bedside.hpp"

#include "app/draw.hpp"
#include "app/sleep_sheet.hpp"
#include "app/station_art.hpp"
#include "app/theme.hpp"
#include "radio_alarm.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace radio
{

namespace
{

constexpr float kW = gfx::kVirtualWidth;
constexpr float kH = gfx::kVirtualHeight;
const Color kDawnTop = Color::rgb(0x1d2b5c);
const Color kDawnMiddle = Color::rgb(0xd9677a);
const Color kDawnLow = Color::rgb(0xffb36b);
const Color kSun = Color::rgb(0xffe2a0);

bool anything_pressed(const InputFrame &input)
{
    return input.pressed != 0U || input.nav != Direction::none ||
           std::hypot(input.stick_x, input.stick_y) > 0.4f ||
           std::hypot(input.stick2_x, input.stick2_y) > 0.4f;
}

std::string clock_text(const Session &session)
{
    char text[8];
    if (session.hour < 0)
        return "--:--";
    std::snprintf(text, sizeof(text), "%02d:%02d", session.hour, session.minute);
    return text;
}

} // namespace

Bedside::Bedside(Session &session) : session_(session)
{
}

bool Bedside::handle(const InputFrame &input, ui::Feedback &feedback)
{
    const bool pressed = anything_pressed(input);
    if (session_.ringing)
    {
        idle_ = 0.0f;
        if (input.is_pressed(Action::confirm))
        {
            session_.wake_up();
            feedback.play(audio::Cue::select);
            session_.toasts.push(ui::StatusKind::success, "Good morning",
                                 session_.has_playing ? session_.playing.name : "", 3.0f);
        }
        else if (input.is_pressed(Action::west))
        {
            session_.snooze(kSnoozeMinutes);
            feedback.play(audio::Cue::back);
            session_.toasts.push(ui::StatusKind::info, "Snoozing",
                                 "Again in " + std::to_string(kSnoozeMinutes) + " minutes.", 3.0f);
        }
        return true; // nothing else while it rings
    }
    if (pressed)
    {
        const bool was_dim = dimmed();
        idle_ = 0.0f;
        session_.slept = false;
        if (was_dim)
        {
            dim_.target = 0.0f; // the press only wakes the screen
            return true;
        }
    }
    return false;
}

void Bedside::update(float dt)
{
    age_ += dt;
    idle_ += dt;
    const bool reduced = session_.settings.reduced_motion;
    const bool bedtime = session_.sleeping() || session_.slept;
    dim_.target = bedtime && idle_ >= kDimAfter && !session_.ringing ? 1.0f : 0.0f;
    wake_.target = session_.ringing ? 1.0f : 0.0f;
    if (reduced)
    {
        dim_.snap(dim_.target);
        wake_.snap(wake_.target);
    }
    else
    {
        // The screen sinks slowly and comes back at once.
        dim_.update(dt, dim_.target > dim_.value ? 2.0f : 12.0f);
        wake_.update(dt, 3.0f);
    }
}

void Bedside::draw_dim(ui::Canvas &canvas, float amount) const
{
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    list.push_opacity(amount);
    list.rounded_rect({0.0f, 0.0f, kW, kH}, 0.0f, Color::rgb(0x000000, 0.97f));
    // The clock drifts a little so nothing stays burnt on the screen.
    const float drift_x = std::sin(age_ * 0.031f) * 60.0f;
    const float drift_y = std::cos(age_ * 0.023f) * 40.0f;
    const float cx = kW * 0.5f + drift_x;
    const float cy = kH * 0.46f + drift_y;
    const Color ink = Color::rgb(0x8a96b8, 0.55f);
    draw_moon(list, cx, cy - 150.0f, 22.0f, ink, Color::rgb(0x000000));
    ui::text(list, fonts.display, clock_text(session_), cx, cy + 40.0f, 150.0f, ink,
             gfx::Align::center);
    std::string line;
    if (session_.sleeping())
        line = "Fading out  \xC2\xB7  stops in " +
               wait_text(static_cast<std::int64_t>(session_.sleep_left));
    else
        line = "The radio is off";
    ui::text(list, fonts.regular, line, cx, cy + 110.0f, 26.0f, ink.with_alpha(0.4f),
             gfx::Align::center);
    if (session_.settings.alarm_on && session_.alarm_at != 0)
    {
        int hour = 0;
        int minute = 0;
        wall_clock(session_.alarm_at, session_.utc_offset, &hour, &minute);
        char alarm[160];
        std::snprintf(alarm, sizeof(alarm), "%02d:%02d  \xC2\xB7  %s", hour, minute,
                      session_.settings.alarm_name.empty() ? "the last station"
                                                           : session_.settings.alarm_name.c_str());
        const float w = fonts.regular.measure(alarm, 24.0f);
        draw_bell(list, cx - w * 0.5f - 22.0f, cy + 160.0f, 22.0f, ink.with_alpha(0.4f));
        ui::text(list, fonts.regular, alarm, cx + 8.0f, cy + 168.0f, 24.0f, ink.with_alpha(0.4f),
                 gfx::Align::center);
    }
    list.pop_opacity();
}

void Bedside::draw_wake(ui::Canvas &canvas, float amount) const
{
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    const float t = session_.ring_time;
    list.push_opacity(amount);
    // The sky brightens as the station rises.
    const float morning = tween::clamp01(t / 20.0f);
    list.gradient_rect({0.0f, 0.0f, kW, kH * 0.62f}, 0.0f,
                       gfx::mix(Color::rgb(0x070b1c), kDawnTop, morning),
                       gfx::mix(Color::rgb(0x2a1f3d), kDawnMiddle, morning));
    list.gradient_rect({0.0f, kH * 0.62f - 1.0f, kW, kH * 0.38f + 1.0f}, 0.0f,
                       gfx::mix(Color::rgb(0x2a1f3d), kDawnMiddle, morning),
                       gfx::mix(Color::rgb(0x3b2330), kDawnLow, morning));
    // The sun comes up over the horizon.
    const float rise =
        session_.settings.reduced_motion ? 1.0f : tween::quint_out(tween::clamp01(t / 12.0f));
    const float sx = kW * 0.5f;
    const float sy = kH * 0.86f - 150.0f * rise;
    list.circle(sx, sy, 420.0f, kSun.with_alpha(0.06f));
    list.circle(sx, sy, 260.0f, kSun.with_alpha(0.10f));
    list.circle(sx, sy, 150.0f, kSun.with_alpha(0.22f));
    list.circle(sx, sy, 92.0f, kSun);
    // The land in front of it.
    list.gradient_rect({0.0f, kH * 0.86f, kW, kH * 0.14f}, 0.0f, Color::rgb(0x2b1626),
                       Color::rgb(0x12080f));

    ui::text(list, fonts.semibold, "GOOD MORNING", kW * 0.5f, 170.0f, 22.0f,
             kWhite.with_alpha(0.8f), gfx::Align::center, 6.0f);
    ui::text(list, fonts.display, clock_text(session_), kW * 0.5f, 380.0f, 200.0f, kWhite,
             gfx::Align::center);
    if (session_.has_playing)
    {
        const radio_station_t &station = session_.playing;
        const float size = 64.0f;
        const float name_w = fonts.semibold.measure(station.name, 30.0f);
        const float x = kW * 0.5f - (size + 22.0f + name_w) * 0.5f;
        draw_station_art(list, fonts, {x, 452.0f, size, size}, 16.0f, station);
        ui::text(list, fonts.semibold, station.name, x + size + 22.0f, 494.0f, 30.0f, kWhite);
        draw_equalizer(list, session_, kW * 0.5f - 18.0f, 580.0f, 36.0f, kWhite.with_alpha(0.8f));
    }
    list.pop_opacity();
}

void Bedside::draw(ui::Canvas &canvas) const
{
    if (dim_.value > 0.01f)
        draw_dim(canvas, tween::smoothstep(dim_.value));
    if (wake_.value > 0.01f)
        draw_wake(canvas, tween::smoothstep(wake_.value));
}

int Bedside::hints(ui::Hint *out, int capacity) const
{
    int count = 0;
    if (session_.ringing && capacity >= 2)
    {
        out[count++] = {ui::Button::cross, "I'm up"};
        out[count++] = {ui::Button::square, "Snooze 9 min"};
    }
    return count;
}

} // namespace radio
