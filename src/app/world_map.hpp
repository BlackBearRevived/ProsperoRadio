// ProsperoRadio - The world as a radio map: every country lit by how much it broadcasts.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/kit.hpp"
#include "radio_sun.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace radio
{

// The kit's offline world (ui/components/country_geometry.inc, baked from
// public-domain Natural Earth data): 250 countries and territories, each with
// its outline and a point where its name goes.
namespace atlas
{
int count();
// The index of an ISO 3166-1 code, any case; -1 when the atlas has none.
int find(std::string_view code);
std::string_view code(int country);
std::string_view name(int country); // plain ASCII, for every font
std::string_view region(int country);
float longitude(int country); // degrees east
float latitude(int country);  // degrees north
// The shortest way round: a longitude difference in -180..180.
float wrap(float degrees);
} // namespace atlas

// The colour of a country that broadcasts this much (0 nothing .. 1 the most).
Color heat_color(float heat);

// The map itself: the camera, the land, the lights and the signals. It knows
// nothing of stations: the screen tells it how bright each country is, which
// one is in focus and which one is on air.
class WorldMap
{
  public:
    static constexpr int kZoomLevels = 3;

    WorldMap();

    void set_bounds(const Rect &bounds);
    const Rect &bounds() const
    {
        return bounds_;
    }
    // One value a country, 0..1; countries past the end are dark.
    void set_heat(std::vector<float> heat);
    float heat(int country) const;

    // The camera follows the focus; snap jumps there at once.
    void set_focus(int country, bool snap);
    int focus() const
    {
        return focus_;
    }
    // The second line of the focus nameplate ("1,204 stations").
    void set_caption(std::string caption)
    {
        caption_ = std::move(caption);
    }
    void set_zoom(int level);
    int zoom() const
    {
        return zoom_;
    }
    // The country on air (-1: none), what plays there, and how loud it is
    // now (0..1).
    void set_on_air(int country, std::string station, float level);
    // A long flight to a country: the camera pulls back, swings round the
    // world and comes down on it; flying() is false again on landing.
    void fly_to(int country);
    bool flying() const
    {
        return flight_.running;
    }

    // The time (seconds since 1970, UTC): the night side is shaded and the
    // sun shown where it stands overhead.
    void set_time(std::int64_t unix_seconds);
    const SubsolarPoint &sun() const
    {
        return sun_;
    }
    // The sun's hour in a country (0..24), from its longitude.
    float solar_hour(int country) const;
    bool morning(int country) const;
    // Morning now: the countries where the sun rose a few hours ago glow,
    // the rest of the world steps back.
    void set_morning(bool on)
    {
        morning_mode_ = on;
    }

    void update(float dt, bool reduced_motion);
    void draw(ui::Canvas &canvas, const ui::Theme &theme) const;

  private:
    struct View
    {
        Rect plot;
        float unit; // pixels a degree
        float cx;   // the camera's longitude
        float cy;   // the camera's latitude, south positive
        float x(float longitude) const;
        float y(float south) const;
    };
    View view() const;
    float zoom_scale() const;
    void aim(bool snap, float dt);

    void draw_land(gfx::DrawList &list, const View &v) const;
    void draw_lights(gfx::DrawList &list, const View &v, float time) const;
    // 0 full day .. 1 full night, at a place.
    float night(float latitude, float longitude) const;
    void draw_night(gfx::DrawList &list, const View &v) const;
    void draw_sun(gfx::DrawList &list, const View &v, float time) const;
    void draw_signal(ui::Canvas &canvas, const View &v, float time) const;
    // What plays, said where it comes from.
    void draw_tag(ui::Canvas &canvas, float x, float y) const;
    void draw_focus(ui::Canvas &canvas, const ui::Theme &theme, const View &v, float time) const;
    void draw_sweep(gfx::DrawList &list, const View &v, float time) const;
    void draw_dial(ui::Canvas &canvas, const ui::Theme &theme, const View &v) const;
    void draw_hud(ui::Canvas &canvas, const ui::Theme &theme) const;

    Rect bounds_{96.0f, 132.0f, 1300.0f, 776.0f};
    std::vector<float> heat_;
    std::string caption_;
    int focus_ = 0;
    int zoom_ = 0;
    int on_air_ = -1;
    std::string station_;
    float level_ = 0.0f;
    bool reduced_ = false;
    tween::Spring longitude_, latitude_, scale_;
    tween::Spring pin_x_, pin_y_; // the focus ring, in degrees
    tween::Spring focus_glow_;    // the country in focus lights up
    // The flight: from where the camera was to the country it lands on.
    tween::Timer flight_;
    float flight_from_ = 0.0f;
    float flight_span_ = 0.0f;
    float flight_lat_from_ = 0.0f;
    float age_ = 0.0f;
    std::int64_t now_ = 0;
    SubsolarPoint sun_{0.0f, 0.0f};
    bool morning_mode_ = false;
    tween::Spring morning_; // 0 the whole world .. 1 morning now
};

} // namespace radio
