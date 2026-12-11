// ProsperoRadio - World: choose a station from the map of everything on air.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/session.hpp"
#include "app/world_map.hpp"
#include "ui/glyphs.hpp"

#include <vector>

namespace radio
{

// The map fills the screen; every country that broadcasts glows, brighter the
// more stations it has. The stick travels from country to country, the deck
// beside the map shows the one in focus and its most listened stations, and
// Triangle spins the world to somewhere unexpected and tunes in there.
class WorldScreen
{
  public:
    enum class Result : std::uint8_t
    {
        none,
        pass,        // not this screen's button (Circle on the map: the app's Back)
        open_player, // confirm on the station that is already playing
    };

    explicit WorldScreen(Session &session);

    // The screen came (back) into view: the map faces what plays, or the
    // country that was in focus.
    void enter();
    // The catalogue changed: how many stations each country has.
    void facets_changed();

    Result handle(const InputFrame &input, ui::Feedback &feedback);
    void update(float dt);
    void draw(ui::Canvas &canvas) const;
    int hints(ui::Hint *out, int capacity) const;

    // The station under the focus in the deck, when there is one.
    const radio_station_t *focused() const;

  private:
    static constexpr int kRows = 6;

    unsigned stations_in(int country) const;
    unsigned rank_of(int country) const;
    void focus_country(int country, bool snap);
    int neighbour(const InputFrame &input) const;
    int by_rank(int step) const;
    void surprise(ui::Feedback &feedback);
    void toggle_morning(ui::Feedback &feedback);
    // L2 / R2 and the morning: the countries they step through.
    bool counts_for_rank(int country) const;
    void land(ui::Feedback &feedback);
    void play_row(int row, ui::Feedback &feedback);
    int rows() const;
    void draw_deck(ui::Canvas &canvas) const;
    void draw_rows(ui::Canvas &canvas, const Rect &area, float alpha) const;

    Session &session_;
    WorldMap map_;
    Catalog stations_;
    unsigned seen_revision_ = ~0U; // the catalogue the kept lists come from
    std::vector<unsigned> counts_; // stations a country, by atlas index
    std::vector<int> ranked_;      // the countries with stations, the most first
    unsigned total_ = 0;           // stations on the map
    int country_ = -1;
    bool deck_ = false; // the station list has the focus
    int row_ = 0;
    float settle_ = 0.0f; // the list is read once the focus rests
    bool want_list_ = false;
    bool surprise_ = false; // play the first station when the flight lands
    bool morning_ = false;  // Morning now: only where the sun rose lately
    std::uint32_t seed_ = 0x9e3779b9u;
    tween::Spring row_y_;
    tween::Spring deck_amount_; // 0 the map has the focus .. 1 the list
    tween::Timer arrive_;       // the deck's content changes country
    ui::Pulse refused_;
    ui::Pulse landed_;
};

} // namespace radio
