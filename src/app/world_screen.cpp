// ProsperoRadio - World: choose a station from the map of everything on air.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/world_screen.hpp"

#include "app/draw.hpp"
#include "app/station_art.hpp"
#include "app/theme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cstring>

namespace radio
{

namespace
{

constexpr Rect kMap{kMargin, 132.0f, 1300.0f, 776.0f};
constexpr Rect kDeck{kMargin + 1320.0f, 132.0f, gfx::kVirtualWidth - 2.0f * kMargin - 1320.0f,
                     776.0f};
constexpr float kRowHeight = 66.0f;
constexpr float kSettle = 0.16f; // seconds the focus rests before its list is read
const Color kCream = Color::rgb(0xffe8b0);

std::string ordinal(unsigned n)
{
    const char *suffix = "th";
    if (n % 100 < 11 || n % 100 > 13)
    {
        if (n % 10 == 1)
            suffix = "st";
        else if (n % 10 == 2)
            suffix = "nd";
        else if (n % 10 == 3)
            suffix = "rd";
    }
    return std::to_string(n) + suffix;
}

} // namespace

WorldScreen::WorldScreen(Session &session) : session_(session)
{
    map_.set_bounds(kMap);
    facets_changed();
}

unsigned WorldScreen::stations_in(int country) const
{
    return country >= 0 && static_cast<std::size_t>(country) < counts_.size()
               ? counts_[static_cast<std::size_t>(country)]
               : 0U;
}

unsigned WorldScreen::rank_of(int country) const
{
    const auto it = std::find(ranked_.begin(), ranked_.end(), country);
    return it == ranked_.end() ? 0U : static_cast<unsigned>(it - ranked_.begin()) + 1U;
}

void WorldScreen::facets_changed()
{
    counts_.assign(static_cast<std::size_t>(atlas::count()), 0U);
    total_ = 0;
    unsigned most = 0;
    for (const radio_facet_t &facet : session_.countries)
    {
        const int country = atlas::find(facet.value);
        if (country < 0)
            continue;
        counts_[static_cast<std::size_t>(country)] += facet.station_count;
        total_ += facet.station_count;
        most = std::max(most, counts_[static_cast<std::size_t>(country)]);
    }
    ranked_.clear();
    std::vector<float> heat(counts_.size(), 0.0f);
    for (int i = 0; i < atlas::count(); ++i)
    {
        const unsigned n = counts_[static_cast<std::size_t>(i)];
        if (n == 0U)
            continue;
        ranked_.push_back(i);
        // Logarithmic: a country with ten stations still shows, and the
        // biggest scenes are not all the same white.
        heat[static_cast<std::size_t>(i)] = 0.08f + 0.92f * std::log1p(static_cast<float>(n)) /
                                                        std::log1p(static_cast<float>(most));
    }
    std::stable_sort(ranked_.begin(), ranked_.end(),
                     [&](int a, int b) { return stations_in(a) > stations_in(b); });
    map_.set_heat(std::move(heat));
    if (country_ < 0 || stations_in(country_) == 0U)
        focus_country(ranked_.empty() ? atlas::find("US") : ranked_.front(), true);
    else
        want_list_ = true; // the same country, a new catalogue
}

void WorldScreen::enter()
{
    deck_ = false;
    deck_amount_.snap(0.0f);
    int country = country_;
    if (session_.has_playing)
    {
        const int playing = atlas::find(session_.playing.country_code);
        if (playing >= 0 && stations_in(playing) != 0U)
            country = playing;
    }
    focus_country(country, true);
}

void WorldScreen::focus_country(int country, bool snap)
{
    if (country < 0)
        return;
    const bool changed = country != country_;
    country_ = country;
    map_.set_focus(country, snap);
    if (changed || snap)
    {
        row_ = 0;
        row_y_.snap(0.0f);
        settle_ = snap ? kSettle : 0.0f;
        want_list_ = true;
        arrive_.start(0.35f);
    }
}

int WorldScreen::neighbour(const InputFrame &input) const
{
    float dx = 0.0f;
    float dy = 0.0f;
    switch (input.nav)
    {
    case Direction::up:
        dy = -1.0f;
        break;
    case Direction::down:
        dy = 1.0f;
        break;
    case Direction::left:
        dx = -1.0f;
        break;
    case Direction::right:
        dx = 1.0f;
        break;
    default:
        return -1;
    }
    // The stick points anywhere between the four directions.
    if (input.nav_from_stick && std::hypot(input.stick_x, input.stick_y) > 0.35f)
    {
        dx = input.stick_x;
        dy = input.stick_y;
    }
    const float fx = atlas::longitude(country_);
    const float fy = -atlas::latitude(country_);
    float best = 1e9f;
    int next = -1;
    for (int i = 0; i < atlas::count(); ++i)
    {
        if (i == country_ || (!ranked_.empty() && stations_in(i) == 0U))
            continue;
        const float x = atlas::wrap(atlas::longitude(i) - fx);
        const float y = -atlas::latitude(i) - fy;
        const float ahead = x * dx + y * dy;
        const float side = std::fabs(x * dy - y * dx);
        if (ahead <= 0.0f || side > ahead * 1.3f)
            continue;
        // Near and straight ahead wins; a busy country pulls a little harder.
        const float cost = (ahead + 2.0f * side) * (1.15f - 0.3f * map_.heat(i));
        if (cost < best)
        {
            best = cost;
            next = i;
        }
    }
    return next;
}

bool WorldScreen::counts_for_rank(int country) const
{
    return !morning_ || map_.morning(country);
}

int WorldScreen::by_rank(int step) const
{
    if (ranked_.empty())
        return -1;
    const unsigned rank = rank_of(country_);
    const int size = static_cast<int>(ranked_.size());
    // From where the focus is to the next country that counts; from off the
    // list, to the busiest that counts.
    int at = static_cast<int>(rank) - 1;
    if (rank == 0U)
        step = 1;
    for (at += step; at >= 0 && at < size; at += step)
    {
        const int country = ranked_[static_cast<std::size_t>(at)];
        if (counts_for_rank(country))
            return country;
    }
    return -1;
}

void WorldScreen::toggle_morning(ui::Feedback &feedback)
{
    if (!morning_)
    {
        // The busiest country in the morning, unless the focus is one.
        int first = -1;
        for (int country : ranked_)
        {
            if (map_.morning(country))
            {
                first = country;
                break;
            }
        }
        if (first < 0)
        {
            feedback.play(audio::Cue::error);
            refused_.trigger();
            session_.toasts.push(ui::StatusKind::info, "Nowhere on air is in the morning",
                                 "Try again in a little while.", 3.0f);
            return;
        }
        morning_ = true;
        if (!map_.morning(country_))
            focus_country(first, false);
        feedback.play(audio::Cue::open, 1.08f);
        unsigned countries = 0;
        unsigned stations = 0;
        for (int country : ranked_)
        {
            if (map_.morning(country))
            {
                ++countries;
                stations += stations_in(country);
            }
        }
        char detail[96];
        std::snprintf(detail, sizeof(detail), "%u countries and %s stations are starting the day.",
                      countries, group_digits(stations).c_str());
        session_.toasts.push(ui::StatusKind::info, "Morning now", detail, 3.5f);
    }
    else
    {
        morning_ = false;
        feedback.play(audio::Cue::back);
    }
    map_.set_morning(morning_);
}

void WorldScreen::surprise(ui::Feedback &feedback)
{
    if (ranked_.size() < 2)
    {
        feedback.play(audio::Cue::error);
        refused_.trigger();
        return;
    }
    // Anywhere on air, the busier the likelier, but never where we are.
    double weight = 0.0;
    for (int country : ranked_)
        weight += country == country_ ? 0.0 : std::sqrt(static_cast<double>(stations_in(country)));
    seed_ = seed_ * 1664525u + 1013904223u + static_cast<std::uint32_t>(session_.clock * 1000.0f);
    double pick = weight * static_cast<double>(seed_ >> 8) / 16777216.0;
    int chosen = ranked_.back();
    for (int country : ranked_)
    {
        if (country == country_)
            continue;
        pick -= std::sqrt(static_cast<double>(stations_in(country)));
        if (pick <= 0.0)
        {
            chosen = country;
            break;
        }
    }
    deck_ = false;
    focus_country(chosen, false);
    map_.fly_to(chosen);
    // The list is read now, so the station is ready when the camera lands.
    settle_ = kSettle;
    surprise_ = true;
    feedback.play(audio::Cue::launch);
    feedback.rumble(0.25f, 0.12f);
}

void WorldScreen::land(ui::Feedback &feedback)
{
    surprise_ = false;
    landed_.trigger();
    if (stations_.fetch(0) == nullptr)
    {
        feedback.play(audio::Cue::error);
        return;
    }
    play_row(0, feedback);
    session_.toasts.push(ui::StatusKind::success,
                         "Tuned in from " + std::string(atlas::name(country_)),
                         stations_.peek(0)->name, 4.0f);
}

void WorldScreen::play_row(int row, ui::Feedback &feedback)
{
    const radio_station_t *station = stations_.fetch(static_cast<unsigned>(row));
    if (station == nullptr)
    {
        feedback.play(audio::Cue::error);
        refused_.trigger();
        return;
    }
    feedback.play(audio::Cue::select);
    session_.play(stations_, static_cast<unsigned>(row));
}

int WorldScreen::rows() const
{
    return stations_.known() ? static_cast<int>(std::min<unsigned>(stations_.total(), kRows)) : 0;
}

const radio_station_t *WorldScreen::focused() const
{
    return deck_ ? stations_.peek(static_cast<unsigned>(row_)) : nullptr;
}

WorldScreen::Result WorldScreen::handle(const InputFrame &input, ui::Feedback &feedback)
{
    if (surprise_ && !map_.flying())
        land(feedback);
    if (map_.flying())
        return Result::none; // hands off the controls until it lands

    if (input.is_pressed(Action::north))
    {
        surprise(feedback);
        return Result::none;
    }

    if (deck_)
    {
        if (input.is_pressed(Action::back) || input.nav == Direction::left)
        {
            deck_ = false;
            feedback.play(audio::Cue::back);
            return Result::none;
        }
        if (input.is_pressed(Action::confirm))
        {
            const radio_station_t *station = stations_.peek(static_cast<unsigned>(row_));
            if (station != nullptr && session_.is_current(*station))
                return Result::open_player;
            play_row(row_, feedback);
            return Result::none;
        }
        if (input.nav == Direction::up || input.nav == Direction::down)
        {
            const int next = row_ + (input.nav == Direction::down ? 1 : -1);
            if (next < 0 || next >= rows())
            {
                if (!input.nav_repeat)
                    feedback.play(audio::Cue::error, 1.0f, 0.0f, 0.5f);
                refused_.trigger();
                return Result::none;
            }
            row_ = next;
            feedback.play(audio::Cue::focus);
        }
        return Result::none;
    }

    if (input.is_pressed(Action::back))
        return Result::pass;
    if (input.is_pressed(Action::confirm))
    {
        if (rows() == 0)
        {
            feedback.play(audio::Cue::error);
            refused_.trigger();
            return Result::none;
        }
        deck_ = true;
        row_ = 0;
        feedback.play(audio::Cue::open);
        return Result::none;
    }
    if (input.is_pressed(Action::r3))
    {
        toggle_morning(feedback);
        return Result::none;
    }
    if (input.is_pressed(Action::west))
    {
        map_.set_zoom((map_.zoom() + 1) % WorldMap::kZoomLevels);
        feedback.play(audio::Cue::rotate);
        return Result::none;
    }
    const int rank_step = input.is_pressed(Action::jump_next)   ? 1
                          : input.is_pressed(Action::jump_prev) ? -1
                                                                : 0;
    if (rank_step != 0)
    {
        const int next = by_rank(rank_step);
        if (next < 0)
        {
            feedback.play(audio::Cue::error);
            refused_.trigger();
            return Result::none;
        }
        focus_country(next, false);
        feedback.play(audio::Cue::tick);
        return Result::none;
    }
    if (input.nav != Direction::none)
    {
        const int next = neighbour(input);
        if (next < 0)
        {
            if (!input.nav_repeat)
                feedback.play(audio::Cue::error, 1.0f, 0.0f, 0.5f);
            refused_.trigger();
            return Result::none;
        }
        focus_country(next, false);
        feedback.play(audio::Cue::tick);
    }
    return Result::none;
}

void WorldScreen::update(float dt)
{
    const bool reduced = session_.settings.reduced_motion;
    // A new catalogue: every country's list, kept ones too, is read again.
    if (seen_revision_ != session_.revision)
    {
        seen_revision_ = session_.revision;
        stations_.invalidate();
    }
    // The list follows the focus once it rests: a sweep across Europe reads
    // one list, not twenty.
    if (want_list_)
    {
        settle_ += dt;
        if (settle_ >= kSettle)
        {
            want_list_ = false;
            ListSpec spec;
            spec.view = View::discover;
            std::snprintf(spec.query.country_code, sizeof(spec.query.country_code), "%s",
                          std::string(atlas::code(country_)).c_str());
            // A country shown before comes back from memory.
            stations_.set_spec(spec);
        }
    }
    if (!want_list_)
        stations_.prefetch(0, kRows - 1);

    map_.set_time(static_cast<std::int64_t>(std::time(nullptr)));
    char caption[96];
    const unsigned count = stations_in(country_);
    // The sun's time there: what the morning goes by.
    const float hour = map_.solar_hour(country_);
    const int minutes = static_cast<int>(hour * 60.0f) % (24 * 60);
    char sun[24];
    std::snprintf(sun, sizeof(sun), "%02d:%02d by the sun", minutes / 60, minutes % 60);
    if (count != 0U)
        std::snprintf(caption, sizeof(caption), "%s stations  \xC2\xB7  %s on air  \xC2\xB7  %s",
                      group_digits(count).c_str(), ordinal(rank_of(country_)).c_str(), sun);
    else
        std::snprintf(caption, sizeof(caption), "No stations yet  \xC2\xB7  %s", sun);
    map_.set_caption(caption);

    const bool on_air = session_.has_playing && session_.active();
    map_.set_on_air(on_air ? atlas::find(session_.playing.country_code) : -1,
                    on_air ? session_.playing.name : "", session_.energy);
    map_.update(dt, reduced);

    deck_amount_.target = deck_ ? 1.0f : 0.0f;
    row_y_.target = static_cast<float>(row_);
    if (reduced)
    {
        deck_amount_.snap(deck_amount_.target);
        row_y_.snap(row_y_.target);
    }
    else
    {
        deck_amount_.update(dt, 14.0f);
        row_y_.update(dt, 18.0f);
    }
    arrive_.update(dt);
    refused_.update(dt, 10.0f);
    landed_.update(dt, 2.5f);
}

void WorldScreen::draw_rows(ui::Canvas &canvas, const Rect &area, float alpha) const
{
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    const ui::Theme &theme = session_.theme;
    if (stations_.known() && stations_.total() == 0U)
    {
        ui::text(list, fonts.regular, "No stations here yet.", area.x + 8.0f, area.y + 40.0f, 22.0f,
                 theme.text_muted);
        return;
    }
    // The focus slides between the rows.
    const float focus = tween::clamp01(deck_amount_.value);
    if (focus > 0.01f)
    {
        const float shake = refused_.value * std::sin(canvas.time * 60.0f) * 5.0f;
        const Rect r{area.x + shake, area.y + row_y_.value * kRowHeight, area.w, kRowHeight - 6.0f};
        list.push_opacity(focus * alpha);
        list.glow(r, 14.0f, 14.0f, kCream.with_alpha(0.18f));
        list.bordered_rect(r, 14.0f, kWhite.with_alpha(0.10f), 2.0f, kCream.with_alpha(0.85f));
        list.pop_opacity();
    }
    for (int i = 0; i < kRows; ++i)
    {
        const float y = area.y + static_cast<float>(i) * kRowHeight;
        const float cy = y + (kRowHeight - 6.0f) * 0.5f;
        // Each row arrives a beat after the one above it.
        const float step = tween::smoothstep((arrive_.progress() - 0.07f * i) / 0.6f);
        const float a = alpha * (0.25f + 0.75f * step);
        list.push_opacity(a);
        list.push_transform(1.0f, 0.0f, 0.0f, (1.0f - step) * 24.0f, 0.0f);
        const radio_station_t *station = stations_.peek(static_cast<unsigned>(i));
        if (station == nullptr)
        {
            if (!stations_.known() || static_cast<unsigned>(i) < stations_.total())
            {
                const float shimmer = 0.05f + 0.03f * std::sin(canvas.time * 3.0f - i * 0.6f);
                list.rounded_rect({area.x + 10.0f, cy - 22.0f, 44.0f, 44.0f}, 10.0f,
                                  kWhite.with_alpha(shimmer));
                list.rounded_rect({area.x + 68.0f, cy - 14.0f, area.w * 0.55f, 12.0f}, 6.0f,
                                  kWhite.with_alpha(shimmer));
                list.rounded_rect({area.x + 68.0f, cy + 6.0f, area.w * 0.35f, 9.0f}, 4.5f,
                                  kWhite.with_alpha(shimmer * 0.7f));
            }
            list.pop_transform();
            list.pop_opacity();
            continue;
        }
        const bool current = session_.is_current(*station);
        draw_station_art(list, fonts, {area.x + 10.0f, cy - 22.0f, 44.0f, 44.0f}, 10.0f, *station);
        const float text_x = area.x + 68.0f;
        const float right = area.x + area.w - 14.0f;
        const float name_w = right - text_x - 36.0f;
        ui::text(list, fonts.semibold, fonts.semibold.font->fit(station->name, 21.0f, name_w),
                 text_x, cy - 2.0f, 21.0f, current ? tone::live : theme.text);
        std::string detail = codec_short(*station);
        if (station->state[0] != '\0')
            detail += std::string("  \xC2\xB7  ") + station->state;
        ui::text(list, fonts.regular, fonts.regular.font->fit(detail, 16.0f, name_w), text_x,
                 cy + 21.0f, 16.0f, theme.text_muted);
        if (current && session_.on_air())
            draw_equalizer(list, session_, right - 22.0f, cy + 10.0f, 20.0f, tone::live);
        else
            ui::text(list, fonts.mono, std::to_string(i + 1), right, cy + 7.0f, 18.0f,
                     theme.text_muted.with_alpha(0.7f), gfx::Align::right);
        list.pop_transform();
        list.pop_opacity();
    }
}

void WorldScreen::draw_deck(ui::Canvas &canvas) const
{
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    const ui::Theme &theme = session_.theme;
    draw_glass(canvas, theme, kDeck, 26.0f);
    const float x = kDeck.x + 30.0f;
    const float w = kDeck.w - 60.0f;
    const float arrive = tween::smoothstep(arrive_.progress());
    const unsigned count = stations_in(country_);
    const float heat = map_.heat(country_);
    const Color tint = count != 0U ? heat_color(heat) : theme.text_muted;

    list.push_opacity(0.35f + 0.65f * arrive);
    list.push_transform(1.0f, 0.0f, 0.0f, (1.0f - arrive) * 18.0f, 0.0f);
    const bool here = session_.has_playing && session_.active() &&
                      atlas::find(session_.playing.country_code) == country_;
    ui::text(list, fonts.semibold, here ? "ON AIR FROM" : "COUNTRY", x, kDeck.y + 46.0f, 15.0f,
             here ? tone::live : tone::teal, gfx::Align::left, 4.0f);
    // The country: its code on a badge in its own colour, then its name.
    const std::string code(atlas::code(country_));
    const Rect badge{x + w - 72.0f, kDeck.y + 26.0f, 72.0f, 40.0f};
    list.bordered_rect(badge, 10.0f, tint.with_alpha(0.22f), 1.5f, tint);
    ui::text(list, fonts.mono, code, badge.cx(), badge.cy() + 8.0f, 22.0f, theme.text,
             gfx::Align::center);
    const std::string name(atlas::name(country_));
    float size = 44.0f;
    while (size > 28.0f && fonts.display.measure(name, size) > w)
        size -= 2.0f;
    ui::text(list, fonts.display, fonts.display.font->fit(name, size, w), x, kDeck.y + 118.0f, size,
             theme.text);
    ui::text(list, fonts.regular, std::string(atlas::region(country_)), x, kDeck.y + 150.0f, 20.0f,
             theme.text_muted);

    // How much it broadcasts, and its place in the world.
    const float big = 58.0f;
    const std::string number = group_digits(count);
    const float nw = ui::text(list, fonts.display, number, x, kDeck.y + 238.0f, big, tint);
    ui::text(list, fonts.regular, count == 1U ? "station" : "stations", x + nw + 12.0f,
             kDeck.y + 238.0f, 22.0f, theme.text_muted);
    const float share =
        total_ != 0U ? static_cast<float>(count) / static_cast<float>(total_) : 0.0f;
    const Rect track{x, kDeck.y + 262.0f, w, 6.0f};
    list.rounded_rect(track, 3.0f, kWhite.with_alpha(0.08f));
    // A small share still shows as a sliver.
    const float fill = count != 0U ? std::max(0.015f, std::sqrt(share)) : 0.0f;
    list.rounded_rect({track.x, track.y, track.w * fill * arrive, track.h}, 3.0f, tint);
    char line[96];
    if (count != 0U)
        std::snprintf(line, sizeof(line), "%s on air  \xC2\xB7  %.1f%% of every station",
                      ordinal(rank_of(country_)).c_str(), static_cast<double>(share * 100.0f));
    else
        std::snprintf(line, sizeof(line), "Nobody broadcasts here yet");
    ui::text(list, fonts.regular, line, x, kDeck.y + 296.0f, 18.0f, theme.text_muted);
    list.pop_transform();
    list.pop_opacity();

    list.rounded_rect({x, kDeck.y + 326.0f, w, 1.5f}, 0.0f, kWhite.with_alpha(0.10f));
    ui::text(list, fonts.semibold, "MOST LISTENED", x, kDeck.y + 366.0f, 15.0f,
             deck_ ? kCream : theme.text_muted, gfx::Align::left, 4.0f);
    draw_rows(canvas, {kDeck.x + 14.0f, kDeck.y + 386.0f, kDeck.w - 28.0f, kRows * kRowHeight},
              1.0f);
}

void WorldScreen::draw(ui::Canvas &canvas) const
{
    map_.draw(canvas, session_.theme);
    draw_deck(canvas);
    // Landing from a surprise: a flash of light over the map.
    if (landed_.value > 0.01f)
        canvas.list.rounded_rect(kMap, 26.0f, kCream.with_alpha(0.12f * landed_.value));
}

int WorldScreen::hints(ui::Hint *out, int capacity) const
{
    int count = 0;
    const auto add = [&](ui::Hint hint)
    {
        if (count < capacity)
            out[count++] = hint;
    };
    if (map_.flying())
        return count; // nothing to press until it lands
    if (deck_)
    {
        const radio_station_t *station = focused();
        add({ui::Button::cross,
             station != nullptr && session_.is_current(*station) ? "Now Playing" : "Play"});
        add({ui::Button::circle, "Map"});
        add({ui::Button::triangle, "Surprise me"});
        return count;
    }
    add({ui::Button::cross, "Stations"});
    add({ui::Button::square, "Zoom"});
    add({ui::Button::l2, morning_ ? "Busiest in the morning" : "Busiest", ui::Button::r2});
    add({ui::Button::triangle, "Surprise me"});
    add({ui::Button::right_stick, morning_ ? "Whole world" : "Morning now"});
    return count;
}

} // namespace radio
