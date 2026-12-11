// ProsperoRadio - Song history: what the stations played, and the songs liked.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/songs_screen.hpp"

#include "app/draw.hpp"
#include "app/station_art.hpp"
#include "app/theme.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace radio
{

namespace
{

constexpr Rect kList{96.0f, 196.0f, 1040.0f, 712.0f};
constexpr Rect kDetail{1184.0f, 196.0f, 640.0f, 712.0f};
const Color kRose = Color::rgb(0xff6f91);

// Two lobes and a point: a heart filling a square of `size`.
void heart(gfx::DrawList &list, float cx, float cy, float size, Color color)
{
    const float r = size * 0.27f;
    list.circle(cx - r * 0.95f, cy - r * 0.55f, r, color);
    list.circle(cx + r * 0.95f, cy - r * 0.55f, r, color);
    list.triangle({cx - size * 0.5f, cy - r * 0.45f, size, size * 0.62f}, color, 0.0f, 3.14159f);
}

std::string song_name(const SongEntry &entry, std::string *artist)
{
    std::string name;
    split_song(entry.title, artist, &name);
    return name;
}

radio_station_t art_station(const SongEntry &entry)
{
    radio_station_t station{};
    std::snprintf(station.uuid, sizeof(station.uuid), "%s", entry.uuid.c_str());
    std::snprintf(station.name, sizeof(station.name), "%s", entry.station.c_str());
    std::snprintf(station.country_code, sizeof(station.country_code), "%s", entry.country.c_str());
    return station;
}

} // namespace

SongsScreen::SongsScreen(Session &session) : session_(session)
{
    list_.style.theme = session.theme;
    list_.style.row_height = 84.0f;
    list_.style.gap = 4.0f;
    list_.style.padding = 18.0f;
    list_.style.title_size = 26.0f;
    list_.style.leading_width = 76.0f;
    list_.style.highlight.kind = ui::HighlightKind::tint;
    list_.set_bounds(kList);
    list_.leading =
        [this](ui::Canvas &canvas, const Rect &box, const ui::ListItem &item, int, float)
    {
        const auto &entries = session_.songs.entries();
        if (item.tag < 0 || static_cast<std::size_t>(item.tag) >= entries.size())
            return;
        const SongEntry &entry = entries[static_cast<std::size_t>(item.tag)];
        const float size = 56.0f;
        draw_station_art(canvas.list, canvas.fonts,
                         {box.x + 4.0f, box.cy() - size * 0.5f, size, size}, 12.0f,
                         art_station(entry));
    };
    list_.trailing =
        [this](ui::Canvas &canvas, const Rect &row, const ui::ListItem &item, int, float)
    {
        const auto &entries = session_.songs.entries();
        if (item.tag < 0 || static_cast<std::size_t>(item.tag) >= entries.size())
            return;
        const SongEntry &entry = entries[static_cast<std::size_t>(item.tag)];
        const float right = row.x + row.w - 22.0f;
        ui::text(canvas.list, canvas.fonts.mono, time_ago(entry.time, now_), right,
                 baseline_for(row.cy(), 19.0f), 19.0f, session_.theme.text_muted,
                 gfx::Align::right);
        if (entry.liked)
            heart(canvas.list, right - 168.0f, row.cy(), 22.0f, kRose);
    };
}

void SongsScreen::open(ui::Feedback &feedback)
{
    open_ = true;
    age_ = 0.0f;
    built_revision_ = ~0U;
    now_ = Session::now();
    rebuild();
    list_.enter();
    list_.set_active(true);
    feedback.play(audio::Cue::open);
}

void SongsScreen::rebuild()
{
    const auto &entries = session_.songs.entries();
    const int held = focused_entry();
    std::vector<ui::ListItem> items;
    const char *section = nullptr;
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const SongEntry &entry = entries[i];
        if (liked_only_ && !entry.liked)
            continue;
        const char *here = time_section(entry.time, now_);
        if (section == nullptr || std::strcmp(here, section) != 0)
        {
            ui::ListItem title;
            title.title = here;
            title.header = true;
            title.tag = -1;
            items.push_back(std::move(title));
            section = here;
        }
        ui::ListItem item;
        std::string artist;
        item.title = song_name(entry, &artist);
        item.subtitle = artist.empty() ? entry.station : artist + "  \xC2\xB7  " + entry.station;
        item.tag = static_cast<int>(i);
        items.push_back(std::move(item));
    }
    list_.set_items(std::move(items));
    // The focus keeps to its song when the list is built again.
    int focus = -1;
    for (std::size_t i = 0; i < list_.items().size(); ++i)
    {
        const int tag = list_.items()[i].tag;
        if (tag >= 0 && (focus < 0 || tag == held))
            focus = static_cast<int>(i);
        if (tag == held && held >= 0)
            break;
    }
    if (focus >= 0)
        list_.set_focus(focus, true);
    built_revision_ = session_.songs_revision;
}

int SongsScreen::focused_entry() const
{
    if (list_.items().empty())
        return -1;
    return list_.items()[static_cast<std::size_t>(list_.focus())].tag;
}

bool SongsScreen::play_again(std::size_t entry, ui::Feedback &feedback)
{
    const SongEntry &song = session_.songs.entries()[entry];
    // The catalogue is searched by name; the right station is the one with
    // the same identity.
    ListSpec spec;
    spec.view = View::discover;
    std::snprintf(spec.query.name, sizeof(spec.query.name), "%s", song.station.c_str());
    std::snprintf(spec.query.country_code, sizeof(spec.query.country_code), "%s",
                  song.country.c_str());
    again_.set_spec(spec);
    for (unsigned i = 0; i < Catalog::kPageSize * 2U; ++i)
    {
        const radio_station_t *station = again_.fetch(i);
        if (station == nullptr)
            break;
        if (song.uuid == station->uuid)
        {
            feedback.play(audio::Cue::select);
            feedback.rumble(0.3f, 0.04f);
            session_.play(again_, i);
            return true;
        }
    }
    feedback.play(audio::Cue::error, 1.0f, 0.0f, 0.6f);
    session_.toasts.push(ui::StatusKind::warning, "That station is not in the catalogue",
                         "It may have closed, or the catalogue needs an update.", 4.0f);
    return false;
}

SongsScreen::Result SongsScreen::handle(const InputFrame &input, ui::Feedback &feedback)
{
    if (input.is_pressed(Action::back))
    {
        feedback.play(audio::Cue::back);
        open_ = false;
        return Result::close;
    }
    if (input.is_pressed(Action::west))
    {
        liked_only_ = !liked_only_;
        feedback.play(audio::Cue::tab, liked_only_ ? 1.04f : 0.96f);
        rebuild();
        return Result::none;
    }
    const int entry = focused_entry();
    if (input.is_pressed(Action::north) && entry >= 0)
    {
        session_.toggle_like(static_cast<std::size_t>(entry), feedback);
        return Result::none;
    }
    if (list_.handle(input, feedback) == ui::Event::activated && entry >= 0 &&
        play_again(static_cast<std::size_t>(entry), feedback))
    {
        open_ = false;
        return Result::played;
    }
    return Result::none;
}

void SongsScreen::update(float dt)
{
    age_ += dt;
    amount_.target = open_ ? 1.0f : 0.0f;
    amount_.update(dt, session_.settings.reduced_motion ? 40.0f : 10.0f);
    list_.style.reduced_motion = session_.settings.reduced_motion;
    if (open_ && built_revision_ != session_.songs_revision)
    {
        now_ = Session::now();
        rebuild();
    }
    const int entry = focused_entry();
    if (entry != shown_entry_)
    {
        shown_entry_ = entry;
        swap_.start(0.35f);
    }
    swap_.update(dt);
    list_.update(dt);
}

void SongsScreen::draw_detail(ui::Canvas &canvas, const Rect &box) const
{
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    const ui::Theme &theme = session_.theme;
    draw_glass(canvas, theme, box, 32.0f);
    const auto &entries = session_.songs.entries();
    if (shown_entry_ < 0 || static_cast<std::size_t>(shown_entry_) >= entries.size())
        return;
    const SongEntry &entry = entries[static_cast<std::size_t>(shown_entry_)];
    const float t = swap_.running ? tween::quint_out(swap_.progress()) : 1.0f;
    const float dy = session_.settings.reduced_motion ? 0.0f : 18.0f * (1.0f - t);
    list.push_opacity(t);
    const float x = box.x + 48.0f;
    const float w = box.w - 96.0f;
    const ArtColors colors = art_colors(entry.uuid.c_str());

    // The station's artwork, large, with the song's light behind it.
    const Rect art{x, box.y + 48.0f + dy, 220.0f, 220.0f};
    list.glow(art, 30.0f, 40.0f, colors.accent.with_alpha(0.35f));
    draw_station_art(list, fonts, art, 30.0f, art_station(entry));
    if (entry.liked)
    {
        list.circle(art.x + art.w - 10.0f, art.y + 10.0f, 30.0f, tone::ink.with_alpha(0.8f));
        heart(list, art.x + art.w - 10.0f, art.y + 12.0f, 30.0f, kRose);
    }

    std::string artist;
    const std::string name = song_name(entry, &artist);
    float y = art.y + art.h + 84.0f;
    const std::vector<std::string> lines = fonts.display.font->wrap(name, 52.0f, w);
    for (std::size_t i = 0; i < std::min<std::size_t>(lines.size(), 2); ++i)
    {
        ui::text(list, fonts.display, fonts.display.font->fit(lines[i], 52.0f, w), x - 2.0f, y,
                 52.0f, theme.text);
        y += 60.0f;
    }
    if (!artist.empty())
    {
        ui::text(list, fonts.semibold, fonts.semibold.font->fit(artist, 30.0f, w), x, y + 4.0f,
                 30.0f, gfx::mix(colors.accent, kWhite, 0.45f));
        y += 48.0f;
    }
    y += 30.0f;
    list.rounded_rect({x, y - 22.0f, w, 1.5f}, 0.75f, kWhite.with_alpha(0.12f));
    y += 24.0f;
    ui::text(list, fonts.semibold, "HEARD ON", x, y, 16.0f, theme.text_muted, gfx::Align::left,
             3.0f);
    y += 38.0f;
    std::string station = entry.station;
    if (!entry.country.empty())
        station += "  \xC2\xB7  " + ui::upper(entry.country);
    ui::text(list, fonts.regular, fonts.regular.font->fit(station, 26.0f, w), x, y, 26.0f,
             theme.text);
    y += 40.0f;
    ui::text(list, fonts.mono, time_ago(entry.time, now_), x, y, 22.0f, theme.text_muted);
    list.pop_opacity();
}

void SongsScreen::draw(ui::Canvas &canvas) const
{
    const float shown = amount_.value;
    if (shown <= 0.01f)
        return;
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    const ui::Theme &theme = session_.theme;
    const float in = tween::stagger(age_, 0, 0.07f, 0.5f);
    const float slide = session_.settings.reduced_motion ? 0.0f : 24.0f * (1.0f - shown);
    list.push_opacity(tween::smoothstep(shown));
    list.push_transform(1.0f, 0.0f, 0.0f, 0.0f, slide);

    ui::text(list, fonts.display, "Song history", kMargin, 116.0f, 44.0f, theme.text);
    const std::size_t total = session_.songs.entries().size();
    const std::size_t liked = session_.songs.liked_count();
    char counts[64];
    std::snprintf(counts, sizeof(counts), "%zu %s  \xC2\xB7  %zu liked", total,
                  total == 1 ? "song" : "songs", liked);
    const float title_w = fonts.display.measure("Song history", 44.0f);
    ui::text(list, fonts.regular, counts, kMargin + title_w + 28.0f, 116.0f, 24.0f,
             theme.text_muted);

    // The filter, as two pills; Square flips it.
    float px = kDetail.x + kDetail.w;
    for (int i = 1; i >= 0; --i)
    {
        const char *label = i == 0 ? "All songs" : "Liked";
        const bool on = (i == 1) == liked_only_;
        const float w = fonts.semibold.measure(label, 21.0f) + 44.0f;
        px -= w;
        const Rect pill{px, 84.0f, w, 44.0f};
        list.rounded_rect(pill, 22.0f, on ? kWhite.with_alpha(0.92f) : kWhite.with_alpha(0.08f));
        ui::text(list, fonts.semibold, label, pill.cx(), baseline_for(pill.cy(), 21.0f), 21.0f,
                 on ? tone::ink : theme.text, gfx::Align::center);
        px -= 12.0f;
    }

    list.push_opacity(in);
    if (list_.items().empty())
    {
        const char *text = liked_only_
                               ? "No liked songs yet. Press Triangle on a song to keep it here."
                               : "Songs appear here as stations name them. Not every station "
                                 "does: many send only their own name.";
        ui::paragraph(list, fonts.regular, text, kList.x, kList.y + 60.0f, 28.0f, kList.w - 80.0f,
                      40.0f, theme.text_muted, 3);
    }
    else
    {
        list_.draw(canvas);
        draw_detail(canvas, kDetail);
    }
    list.pop_opacity();
    list.pop_transform();
    list.pop_opacity();
}

int SongsScreen::hints(ui::Hint *out, int capacity) const
{
    int count = 0;
    const auto add = [&](ui::Hint hint)
    {
        if (count < capacity)
            out[count++] = hint;
    };
    const int entry = focused_entry();
    if (entry >= 0)
    {
        add({ui::Button::cross, "Play station"});
        add({ui::Button::triangle,
             session_.songs.entries()[static_cast<std::size_t>(entry)].liked ? "Unlike" : "Like"});
    }
    add({ui::Button::square, liked_only_ ? "All songs" : "Liked only"});
    add({ui::Button::circle, "Back"});
    return count;
}

} // namespace radio
