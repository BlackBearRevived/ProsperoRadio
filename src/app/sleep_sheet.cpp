// ProsperoRadio - Sleep and wake-up: the sleep timer and the alarm, set in one place.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/sleep_sheet.hpp"

#include "app/draw.hpp"
#include "app/theme.hpp"
#include "radio_alarm.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>

namespace radio
{

namespace
{

constexpr Rect kPanel{460.0f, 96.0f, 1000.0f, 876.0f};
constexpr float kPad = 48.0f;

enum Row : int
{
    kSleep = 1,
    kFade,
    kStops,
    kWakeHeader,
    kAlarm,
    kHour,
    kMinute,
    kStation,
    kRings,
};

constexpr int kSleepMinutes[] = {0, 15, 30, 45, 60, 90};
constexpr int kFadeMinutes[] = {1, 5, 10, 15};

int index_of(const int *values, int count, int value)
{
    for (int i = 0; i < count; ++i)
        if (values[i] == value)
            return i;
    return 0;
}

std::string two_digits(int value)
{
    char text[8];
    std::snprintf(text, sizeof(text), "%02d", value);
    return text;
}

} // namespace

void draw_moon(gfx::DrawList &list, float cx, float cy, float radius, Color color, Color behind)
{
    list.circle(cx, cy, radius, color);
    list.circle(cx + radius * 0.45f, cy - radius * 0.3f, radius * 0.88f, behind);
}

void draw_bell(gfx::DrawList &list, float cx, float cy, float size, Color color)
{
    const float s = size / 24.0f;
    list.circle(cx, cy - 4.0f * s, 7.0f * s, color);
    list.rounded_rect({cx - 7.0f * s, cy - 4.0f * s, 14.0f * s, 9.0f * s}, 1.0f * s, color);
    list.rounded_rect({cx - 10.0f * s, cy + 4.0f * s, 20.0f * s, 3.0f * s}, 1.5f * s, color);
    list.circle(cx, cy + 9.5f * s, 2.5f * s, color);
}

SleepSheet::SleepSheet(Session &session) : session_(session)
{
    form_.style.theme = session.theme;
    form_.style.on_page = false;
    form_.style.description_inline = false;
    form_.style.control_width = 360.0f;
    form_.style.number_width = 110.0f;
    form_.style.row_height = 56.0f;
    form_.style.label_size = 26.0f;
    form_.set_bounds(
        {kPanel.x + kPad - 16.0f, kPanel.y + 146.0f, kPanel.w - 2.0f * kPad + 32.0f, 600.0f});
}

void SleepSheet::build()
{
    const Settings &s = session_.settings;
    form_.clear();
    int sleep = 0;
    if (session_.sleeping())
    {
        // The choice nearest to what is left.
        const float left = session_.sleep_left / 60.0f;
        for (int i = 1; i < static_cast<int>(std::size(kSleepMinutes)); ++i)
            if (static_cast<float>(kSleepMinutes[i]) >= left - 0.01f)
            {
                sleep = i;
                break;
            }
        if (sleep == 0)
            sleep = static_cast<int>(std::size(kSleepMinutes)) - 1;
    }
    form_
        .add_choice(kSleep, "Sleep timer",
                    {"Off", "15 min", "30 min", "45 min", "1 hour", "90 min"}, sleep)
        .description = "The radio fades out and stops. Choosing starts the timer again.";
    form_
        .add_choice(
            kFade, "Fade out over", {"1 min", "5 min", "10 min", "15 min"},
            index_of(kFadeMinutes, static_cast<int>(std::size(kFadeMinutes)), s.sleep_fade_minutes))
        .description = "The last minutes of the timer, from full volume to silence.";
    form_.add_value(kStops, "Radio stops", "");
    form_.add_header("Wake-up");
    form_.add_toggle(kAlarm, "Wake me up", s.alarm_on).description =
        "Leave ProsperoRadio open and the console on: at that time the station starts quietly "
        "and rises to full volume over a minute.";
    ui::FormRow &hour = form_.add_stepper(kHour, "Hour", s.alarm_hour, 0, 23);
    hour.stepper.format = two_digits;
    hour.description = "The console's own clock, in its time zone.";
    ui::FormRow &minute = form_.add_stepper(kMinute, "Minute", s.alarm_minute, 0, 55, 5);
    minute.stepper.format = two_digits;
    form_.add_action(kStation, "Station").description = "Cross: the station playing now wakes you.";
    form_.add_value(kRings, "Rings", "");
    refresh_texts();
}

void SleepSheet::refresh_texts()
{
    const Session &s = session_;
    form_.set_value_text(kStops, s.sleeping()
                                     ? "in " + wait_text(static_cast<std::int64_t>(s.sleep_left))
                                     : "No timer");
    form_.set_disabled(kHour, !s.settings.alarm_on);
    form_.set_disabled(kMinute, !s.settings.alarm_on);
    form_.set_disabled(kStation, !s.settings.alarm_on);
    if (ui::FormRow *row = form_.row(kStation))
        row->text =
            s.settings.alarm_name.empty() ? "The last station played" : s.settings.alarm_name;
    std::string rings = "Off";
    if (s.settings.alarm_on && s.alarm_at != 0)
    {
        int hour = 0;
        int minute = 0;
        wall_clock(s.alarm_at, s.utc_offset, &hour, &minute);
        char text[64];
        std::snprintf(text, sizeof(text), "%02d:%02d%s, in ", hour, minute,
                      s.offset_known ? "" : " UTC");
        rings = text + wait_text(s.alarm_at - s.utc);
    }
    form_.set_value_text(kRings, rings);
}

void SleepSheet::open(ui::Feedback &feedback)
{
    open_ = true;
    age_ = 0.0f;
    build();
    form_.enter();
    form_.set_active(true);
    feedback.play(audio::Cue::open);
}

void SleepSheet::apply(int row, ui::Feedback &feedback)
{
    Settings &s = session_.settings;
    switch (row)
    {
    case kSleep:
    {
        const int minutes = kSleepMinutes[form_.choice_index(kSleep)];
        if (minutes == 0)
            session_.cancel_sleep();
        else
            session_.start_sleep(minutes);
        break;
    }
    case kFade:
        s.sleep_fade_minutes = kFadeMinutes[form_.choice_index(kFade)];
        break;
    case kAlarm:
        s.alarm_on = form_.toggle_value(kAlarm);
        // Turned on without a station: the one playing now, when there is one.
        if (s.alarm_on && s.alarm_uuid.empty())
            session_.choose_alarm_station();
        session_.arm_alarm();
        break;
    case kHour:
        s.alarm_hour = form_.stepper_value(kHour);
        session_.arm_alarm();
        break;
    case kMinute:
        s.alarm_minute = form_.stepper_value(kMinute);
        session_.arm_alarm();
        break;
    case kStation:
        if (session_.choose_alarm_station())
        {
            feedback.play(audio::Cue::select);
            session_.toasts.push(ui::StatusKind::success, "Wake-up station",
                                 session_.settings.alarm_name, 2.5f);
        }
        else
        {
            feedback.play(audio::Cue::error);
            session_.toasts.push(ui::StatusKind::info, "Play a station first",
                                 "The station playing becomes the one that wakes you.", 3.0f);
            return;
        }
        break;
    default:
        return;
    }
    dirty_ = true;
    refresh_texts();
}

bool SleepSheet::handle(const InputFrame &input, ui::Feedback &feedback)
{
    const ui::Event event = form_.handle(input, feedback);
    if (event == ui::Event::changed || event == ui::Event::activated)
        apply(form_.changed_id(), feedback);
    if (event == ui::Event::cancelled || input.is_pressed(Action::menu))
    {
        open_ = false;
        form_.set_active(false);
        if (dirty_)
        {
            session_.save_settings();
            dirty_ = false;
        }
        feedback.play(audio::Cue::back);
        return true;
    }
    return false;
}

void SleepSheet::update(float dt)
{
    age_ += dt;
    amount_.target = open_ ? 1.0f : 0.0f;
    amount_.update(dt, session_.settings.reduced_motion ? 40.0f : 10.0f);
    form_.style.reduced_motion = session_.settings.reduced_motion;
    if (open_)
        refresh_texts();
    form_.update(dt);
}

void SleepSheet::draw(ui::Canvas &canvas) const
{
    const float shown = amount_.value;
    if (shown <= 0.01f)
        return;
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    const ui::Theme &theme = session_.theme;
    const float rise = session_.settings.reduced_motion ? 0.0f : 30.0f * (1.0f - shown);
    list.push_opacity(tween::smoothstep(shown));
    list.rounded_rect({0.0f, 0.0f, gfx::kVirtualWidth, gfx::kVirtualHeight}, 0.0f,
                      tone::night.with_alpha(0.55f));
    list.push_transform(1.0f, 0.0f, 0.0f, 0.0f, rise);
    draw_glass(canvas, theme, kPanel, 34.0f);

    // A night sky in the corner of the panel: the moon and three stars.
    const float mx = kPanel.x + kPad + 30.0f;
    const float my = kPanel.y + kPad + 34.0f;
    list.circle(mx, my, 46.0f, tone::gold.with_alpha(0.08f));
    draw_moon(list, mx, my, 26.0f, tone::gold, Color::rgb(0x1a2433));
    for (int i = 0; i < 3; ++i)
    {
        const float twinkle = 0.5f + 0.5f * std::sin(age_ * 1.7f + static_cast<float>(i) * 2.1f);
        list.star(mx + 40.0f + 18.0f * static_cast<float>(i),
                  my - 26.0f + 14.0f * static_cast<float>(i % 2), 4.0f,
                  kWhite.with_alpha(0.3f + 0.5f * twinkle));
    }
    ui::text(list, fonts.display, "Sleep and wake-up", mx + 100.0f, my + 14.0f, 44.0f, theme.text);
    char clock[48];
    if (session_.hour >= 0)
        std::snprintf(clock, sizeof(clock), "It is %02d:%02d%s", session_.hour, session_.minute,
                      session_.offset_known ? "" : " UTC");
    else
        std::snprintf(clock, sizeof(clock), "The console has not said the time");
    ui::text(list, fonts.regular, clock, mx + 100.0f, my + 54.0f, 24.0f, theme.text_muted);

    form_.draw(canvas);
    const std::string &help = form_.help_text();
    if (!help.empty())
        ui::paragraph(list, fonts.regular, help, kPanel.x + kPad, kPanel.y + kPanel.h - 70.0f,
                      22.0f, kPanel.w - 2.0f * kPad, 30.0f, theme.text_muted, 2);
    list.pop_transform();
    list.pop_opacity();
}

int SleepSheet::hints(ui::Hint *out, int capacity) const
{
    int count = 0;
    const auto add = [&](ui::Hint hint)
    {
        if (count < capacity)
            out[count++] = hint;
    };
    add({ui::Button::dpad, "Choose"});
    if (form_.focus_id() == kStation)
        add({ui::Button::cross, "Use the station playing"});
    add({ui::Button::circle, "Done"});
    return count;
}

} // namespace radio
