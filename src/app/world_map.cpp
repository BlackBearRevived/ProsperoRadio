// ProsperoRadio - The world as a radio map: every country lit by how much it broadcasts.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/world_map.hpp"

#include "app/theme.hpp"

#include <algorithm>
#include <cmath>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <span>

namespace radio
{

namespace
{

// The records country_geometry.inc fills in: geometry in hundredths of a
// degree, north up (y grows to the south). The final record is background
// land with no code; it is drawn and never chosen.
struct LandPart
{
    int first, count, left, top, right, bottom;
};
struct Country
{
    const char *code, *name, *display_name, *region, *aliases;
    int x, y, color, first, count;
};
#include "ui/components/country_geometry.inc"
constexpr int kCount = static_cast<int>(std::size(kCountries)) - 1;

constexpr float kZoom[WorldMap::kZoomLevels] = {1.15f, 2.6f, 6.0f};
constexpr const char *kZoomNames[WorldMap::kZoomLevels] = {"WORLD", "REGION", "CLOSE"};
constexpr float kDial = 92.0f;       // the tuning dial along the bottom of the map
constexpr float kFlight = 2.6f;      // seconds round the world
constexpr float kRestSouth = -10.0f; // the world view looks a little north of the equator

const Color kOceanTop = Color::rgb(0x0b2234);
const Color kOceanBottom = Color::rgb(0x030b13);
const Color kLand = Color::rgb(0x1a2c3a);
const Color kCream = Color::rgb(0xffe8b0);
const Color kNeedle = Color::rgb(0xff6b57);
const Color kGrid = Color::rgb(0x8fd3dc);
const Color kNight = Color::rgb(0x01040b);
const Color kDusk = Color::rgb(0xff9a5c); // the band where the sun sets or rises
const Color kSun = Color::rgb(0xffd98a);
const Color kDawn = Color::rgb(0xffc46b); // a country in the morning

// Land is lit in cool tones by how much it broadcasts; the lights on it are
// warm (heat_color), like a city seen from orbit.
Color land_color(float heat)
{
    if (heat <= 0.0f)
        return kLand;
    const Color low = Color::rgb(0x1e4350);
    const Color mid = Color::rgb(0x2a7f83);
    const Color high = Color::rgb(0x58c4c0);
    return heat < 0.5f ? gfx::mix(low, mid, heat * 2.0f) : gfx::mix(mid, high, heat * 2.0f - 1.0f);
}

float ease_in_out(float t)
{
    t = tween::clamp01(t);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f;
}

// A stable 0..1 number per country, so each light keeps its own rhythm.
float scatter(int i)
{
    const std::uint32_t h = static_cast<std::uint32_t>(i) * 2654435761u;
    return static_cast<float>(h >> 8) / 16777216.0f;
}

} // namespace

// ---- atlas ----

namespace atlas
{
int count()
{
    return kCount;
}
int find(std::string_view code)
{
    if (code.size() != 2)
        return -1;
    const char a = static_cast<char>(code[0] & ~0x20);
    const char b = static_cast<char>(code[1] & ~0x20);
    for (int i = 0; i < kCount; ++i)
        if (kCountries[i].code[0] == a && kCountries[i].code[1] == b && kCountries[i].code[2] == 0)
            return i;
    return -1;
}
std::string_view code(int country)
{
    return country >= 0 && country < kCount ? kCountries[country].code : "";
}
std::string_view name(int country)
{
    return country >= 0 && country < kCount ? kCountries[country].display_name : "";
}
std::string_view region(int country)
{
    return country >= 0 && country < kCount ? kCountries[country].region : "";
}
float longitude(int country)
{
    return country >= 0 && country < kCount ? kCountries[country].x * 0.01f : 0.0f;
}
float latitude(int country)
{
    return country >= 0 && country < kCount ? -kCountries[country].y * 0.01f : 0.0f;
}
float wrap(float degrees)
{
    return std::remainder(degrees, 360.0f);
}
} // namespace atlas

Color heat_color(float heat)
{
    struct Stop
    {
        float at;
        std::uint32_t rgb;
    };
    static constexpr Stop kStops[] = {
        {0.0f, 0x1f5a68}, {0.3f, 0x24908f}, {0.55f, 0x6cdbd9}, {0.78f, 0xffd166}, {1.0f, 0xff8a5c}};
    heat = tween::clamp01(heat);
    for (std::size_t i = 1; i < std::size(kStops); ++i)
    {
        if (heat <= kStops[i].at)
        {
            const float t = (heat - kStops[i - 1].at) / (kStops[i].at - kStops[i - 1].at);
            return gfx::mix(Color::rgb(kStops[i - 1].rgb), Color::rgb(kStops[i].rgb), t);
        }
    }
    return Color::rgb(kStops[std::size(kStops) - 1].rgb);
}

// ---- the map ----

float WorldMap::View::x(float longitude) const
{
    return plot.cx() + atlas::wrap(longitude - cx) * unit;
}

float WorldMap::View::y(float south) const
{
    return plot.cy() + (south - cy) * unit;
}

WorldMap::WorldMap()
{
    focus_glow_.snap(1.0f);
    aim(true, 0.0f);
}

void WorldMap::set_bounds(const Rect &bounds)
{
    bounds_ = bounds;
}

void WorldMap::set_heat(std::vector<float> heat)
{
    heat_ = std::move(heat);
}

float WorldMap::heat(int country) const
{
    return country >= 0 && static_cast<std::size_t>(country) < heat_.size()
               ? heat_[static_cast<std::size_t>(country)]
               : 0.0f;
}

void WorldMap::set_focus(int country, bool snap)
{
    if (country < 0 || country >= kCount)
        return;
    if (country != focus_)
        focus_glow_.snap(0.0f);
    focus_ = country;
    if (snap)
    {
        flight_.running = false;
        aim(true, 0.0f);
    }
}

void WorldMap::set_zoom(int level)
{
    zoom_ = std::clamp(level, 0, kZoomLevels - 1);
}

void WorldMap::set_on_air(int country, std::string station, float level)
{
    on_air_ = country;
    station_ = std::move(station);
    level_ = tween::clamp01(level);
}

void WorldMap::fly_to(int country)
{
    if (country < 0 || country >= kCount)
        return;
    flight_from_ = longitude_.value;
    float span = atlas::wrap(atlas::longitude(country) - flight_from_);
    // A short hop still goes once round the world: the spin is the show.
    if (std::fabs(span) < 150.0f)
        span += span < 0.0f ? -360.0f : 360.0f;
    flight_span_ = span;
    flight_lat_from_ = latitude_.value;
    focus_glow_.snap(0.0f);
    focus_ = country;
    zoom_ = std::max(zoom_, 1);
    if (reduced_)
    {
        aim(true, 0.0f);
        return;
    }
    flight_.start(kFlight);
}

float WorldMap::zoom_scale() const
{
    return kZoom[zoom_];
}

void WorldMap::aim(bool snap, float dt)
{
    const float lon = atlas::longitude(focus_);
    const float south = -atlas::latitude(focus_);
    const float scale = zoom_scale();
    const float rest_south = zoom_ == 0 ? kRestSouth : south;
    if (flight_.running)
    {
        // Out, round and down: the camera rises to see the whole world and
        // settles on the country as it arrives.
        const float p = flight_.progress();
        const float e = ease_in_out(p);
        longitude_.snap(flight_from_ + flight_span_ * e);
        latitude_.snap(tween::lerp(flight_lat_from_, rest_south, ease_in_out(p * 1.2f - 0.2f)));
        const float lift = std::sin(3.14159265f * p);
        scale_.snap(tween::lerp(1.0f, scale, ease_in_out(p * 1.6f - 0.6f)) * (1.0f - 0.32f * lift));
        pin_x_.snap(lon);
        pin_y_.snap(south);
        return;
    }
    scale_.target = scale;
    // The camera always faces the focus: moving east turns the world under it.
    longitude_.target = longitude_.value + atlas::wrap(lon - longitude_.value);
    latitude_.target = rest_south;
    pin_x_.target = pin_x_.value + atlas::wrap(lon - pin_x_.value);
    pin_y_.target = south;
    for (tween::Spring *spring : {&scale_, &longitude_, &latitude_, &pin_x_, &pin_y_})
    {
        if (snap || reduced_)
            spring->snap(spring->target);
        else
            spring->update(dt, spring == &scale_ ? 7.0f : 9.0f);
    }
}

void WorldMap::set_time(std::int64_t unix_seconds)
{
    if (unix_seconds == now_)
        return;
    now_ = unix_seconds;
    sun_ = subsolar_point(unix_seconds);
}

float WorldMap::solar_hour(int country) const
{
    if (country < 0 || country >= kCount)
        return 0.0f;
    return radio::solar_hour(sun_, atlas::longitude(country));
}

bool WorldMap::morning(int country) const
{
    return now_ != 0 && is_morning(solar_hour(country));
}

float WorldMap::night(float latitude, float longitude) const
{
    // Day down to the horizon, a warm band as the sun sets, then darker
    // through twilight to full night 12 degrees below.
    const float elevation = sun_elevation(sun_, latitude, longitude);
    return tween::clamp01((1.0f - elevation) / 13.0f);
}

void WorldMap::update(float dt, bool reduced_motion)
{
    reduced_ = reduced_motion;
    age_ += dt;
    morning_.target = morning_mode_ ? 1.0f : 0.0f;
    if (reduced_)
        morning_.snap(morning_.target);
    else
        morning_.update(dt, 8.0f);
    const bool was_flying = flight_.running;
    flight_.update(dt);
    if (was_flying && !flight_.running)
        longitude_.snap(atlas::wrap(longitude_.value));
    aim(false, dt);
    focus_glow_.target = 1.0f;
    if (reduced_)
        focus_glow_.snap(1.0f);
    else
        focus_glow_.update(dt, 10.0f);
}

WorldMap::View WorldMap::view() const
{
    View v;
    v.plot = {bounds_.x, bounds_.y, bounds_.w, bounds_.h - kDial};
    v.unit = v.plot.w / 360.0f * scale_.value;
    v.cx = atlas::wrap(longitude_.value);
    // Never past a pole: the camera stops where the edge of the world shows.
    const float half = v.plot.h * 0.5f / v.unit;
    const float limit = std::max(0.0f, 90.0f - half);
    v.cy = std::clamp(latitude_.value, -limit, limit);
    if (limit <= 0.0f)
        v.cy = std::clamp(latitude_.value, -kRestSouth, kRestSouth);
    return v;
}

void WorldMap::draw_land(gfx::DrawList &list, const View &v) const
{
    const auto indices = std::span{kIndices};
    const float world = 360.0f * v.unit;
    // Enough copies of the world to fill the window at any scale (the
    // flight pulls back until the world is narrower than the map).
    const float origin = v.plot.cx() - (v.cx + 180.0f) * v.unit; // where -180 lands
    const int first = static_cast<int>(std::floor((v.plot.x - origin) / world)) - 1;
    const int last = static_cast<int>(std::ceil((v.plot.x + v.plot.w - origin) / world));
    const float glow = tween::clamp01(focus_glow_.value);
    for (int copy = first; copy <= last; ++copy)
    {
        const float left = origin + (static_cast<float>(copy) * 360.0f + 180.0f) * v.unit;
        if (left + 180.0f * v.unit < v.plot.x || left - 180.0f * v.unit > v.plot.x + v.plot.w)
            continue;
        list.push_transform(v.unit * 0.01f, 0.0f, 0.0f, left, v.y(0.0f));
        for (int i = 0; i <= kCount; ++i)
        {
            const Country &c = kCountries[i];
            const float h = i < kCount ? heat(i) : 0.0f;
            Color fill = land_color(h);
            if (morning_.value > 0.01f && i < kCount)
            {
                if (h > 0.0f && morning(i))
                    fill = gfx::mix(fill, kDawn, (0.25f + 0.45f * h) * morning_.value);
                else
                    fill = gfx::mix(fill, kOceanBottom, 0.5f * morning_.value);
            }
            if (i == on_air_ && i != focus_)
                fill = gfx::mix(fill, tone::live, 0.45f + 0.35f * level_);
            // Close up the country fills the window: it lights up less.
            if (i == focus_)
                fill = gfx::mix(fill, kCream, (0.2f + 0.7f * glow) * (zoom_ == 2 ? 0.45f : 1.0f));
            for (int j = c.first; j < c.first + c.count; ++j)
            {
                const LandPart &p = kParts[j];
                if (left + p.right * v.unit * 0.01f < v.plot.x ||
                    left + p.left * v.unit * 0.01f > v.plot.x + v.plot.w ||
                    v.y(p.bottom * 0.01f) < v.plot.y || v.y(p.top * 0.01f) > v.plot.y + v.plot.h)
                    continue;
                list.indexed_triangles(kXY, indices.subspan(p.first, p.count), fill);
            }
        }
        list.pop_transform();
    }
}

void WorldMap::draw_lights(gfx::DrawList &list, const View &v, float time) const
{
    const float grow = 0.85f + 0.15f * std::min(scale_.value, 3.0f);
    for (int i = 0; i < kCount; ++i)
    {
        const float h = heat(i);
        if (h <= 0.0f || i == focus_)
            continue;
        const float x = v.x(atlas::longitude(i));
        const float y = v.y(-atlas::latitude(i));
        if (x < v.plot.x - 40.0f || x > v.plot.x + v.plot.w + 40.0f || y < v.plot.y - 40.0f ||
            y > v.plot.y + v.plot.h + 40.0f)
            continue;
        const float phase = scatter(i);
        const float twinkle =
            reduced_ ? 0.85f
                     : 0.62f + 0.38f * std::sin(time * (0.8f + 0.9f * phase) + phase * 6.2832f);
        float r = (1.8f + 4.6f * h) * grow;
        Color tint = heat_color(h);
        const float dark = now_ != 0 ? night(atlas::latitude(i), atlas::longitude(i)) : 0.0f;
        r *= 1.0f + 0.25f * dark;
        if (morning_.value > 0.01f)
        {
            if (morning(i))
                tint = gfx::mix(tint, kDawn, 0.6f * morning_.value);
            else
                r *= 1.0f - 0.45f * morning_.value;
        }
        if (h > 0.45f)
            list.circle(x, y, r * 5.0f, tint.with_alpha(0.06f * twinkle));
        list.circle(x, y, r * 2.6f, tint.with_alpha(0.16f * twinkle));
        list.circle(x, y, r, gfx::mix(kWhite, tint, 0.35f).with_alpha(0.55f + 0.45f * twinkle));
    }
}

void WorldMap::draw_night(gfx::DrawList &list, const View &v) const
{
    if (now_ == 0)
        return;
    // The night is drawn as layers, each where the sun is lower than a
    // step below the horizon: stacked, they shade from dusk to deep night
    // along a smooth curve. Along a meridian the sun's height rises to one
    // peak, and one pole always has it above the horizon, so each layer is
    // the run from the other pole up to one latitude.
    const bool south_dark = sun_.latitude >= 0.0f;
    const float pole = south_dark ? -90.0f : 90.0f;
    const float step = 6.0f;
    const int columns = static_cast<int>(v.plot.w / step) + 3;
    std::vector<float> xy;
    xy.reserve(static_cast<std::size_t>(columns + 2) * 2);
    const float edge_y = south_dark ? v.plot.y + v.plot.h + 4.0f : v.plot.y - 4.0f;
    struct Layer
    {
        float below; // degrees below the horizon
        Color color;
    };
    const Layer layers[] = {
        {-0.8f, kDusk.with_alpha(0.07f)},  {1.5f, kDusk.with_alpha(0.06f)},
        {3.0f, kNight.with_alpha(0.09f)},  {5.0f, kNight.with_alpha(0.09f)},
        {7.0f, kNight.with_alpha(0.09f)},  {9.0f, kNight.with_alpha(0.09f)},
        {12.0f, kNight.with_alpha(0.09f)}, {16.0f, kNight.with_alpha(0.08f)},
    };
    for (const Layer &layer : layers)
    {
        const float threshold = -layer.below;
        xy.clear();
        for (int i = 0; i < columns; ++i)
        {
            const float x = v.plot.x - step + step * static_cast<float>(i);
            const float lon = v.cx + (x - v.plot.cx()) / v.unit;
            float lat = pole; // no night in this column
            if (sun_elevation(sun_, pole, lon) < threshold)
            {
                // From the dark pole the height rises to its peak, then may
                // fall to the other pole, where it is still above the
                // horizon: it crosses the threshold once on the way.
                float dark = pole;
                float light = -pole;
                for (int k = 0; k < 18; ++k)
                {
                    const float mid = 0.5f * (dark + light);
                    if (sun_elevation(sun_, mid, lon) < threshold)
                        dark = mid;
                    else
                        light = mid;
                }
                lat = 0.5f * (dark + light);
            }
            float y = v.y(-lat);
            y = std::clamp(y, v.plot.y - 4.0f, v.plot.y + v.plot.h + 4.0f);
            xy.push_back(x);
            xy.push_back(y);
        }
        const float right = xy[xy.size() - 2];
        xy.push_back(right);
        xy.push_back(edge_y);
        xy.push_back(v.plot.x - step);
        xy.push_back(edge_y);
        list.polygon(xy.data(), static_cast<int>(xy.size() / 2), layer.color);
    }
}

void WorldMap::draw_sun(gfx::DrawList &list, const View &v, float time) const
{
    if (now_ == 0)
        return;
    const float x = v.x(sun_.longitude);
    const float y = v.y(-sun_.latitude);
    if (x < v.plot.x - 60.0f || x > v.plot.x + v.plot.w + 60.0f)
        return;
    const float breathe = reduced_ ? 1.0f : 1.0f + 0.06f * std::sin(time * 1.3f);
    list.circle(x, y, 70.0f * breathe, kSun.with_alpha(0.06f));
    list.circle(x, y, 38.0f * breathe, kSun.with_alpha(0.12f));
    // Rays, turning slowly.
    const float turn = reduced_ ? 0.0f : time * 0.15f;
    for (int i = 0; i < 12; ++i)
    {
        const float a = turn + static_cast<float>(i) * 0.5235988f;
        const float inner = 17.0f;
        const float outer = i % 2 == 0 ? 28.0f : 24.0f;
        list.line(x + std::cos(a) * inner, y + std::sin(a) * inner, x + std::cos(a) * outer,
                  y + std::sin(a) * outer, 2.5f, kSun.with_alpha(0.85f));
    }
    list.circle(x, y, 12.0f, kSun);
    list.circle(x - 3.0f, y - 3.0f, 5.0f, kWhite.with_alpha(0.6f));
}

void WorldMap::draw_tag(ui::Canvas &canvas, float x, float y) const
{
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    const std::string name = fonts.semibold.font->fit(station_, 17.0f, 260.0f);
    const float w = fonts.semibold.measure(name, 17.0f) + 74.0f;
    const Rect tag{x - w * 0.5f, y - 62.0f, w, 34.0f};
    list.bordered_rect(tag, 17.0f, Color::rgb(0x04140e, 0.9f), 1.5f, tone::live.with_alpha(0.8f));
    ui::text(list, fonts.semibold, "LIVE", tag.x + 16.0f, tag.cy() + 5.0f, 13.0f, tone::live,
             gfx::Align::left, 2.0f);
    ui::text(list, fonts.semibold, name, tag.x + 58.0f, tag.cy() + 6.0f, 17.0f, kWhite);
    list.line(x, tag.y + tag.h, x, y - 14.0f, 1.5f, tone::live.with_alpha(0.6f));
}

void WorldMap::draw_signal(ui::Canvas &canvas, const View &v, float time) const
{
    gfx::DrawList &list = canvas.list;
    if (on_air_ < 0)
        return;
    const float ax = v.x(atlas::longitude(on_air_));
    const float ay = v.y(-atlas::latitude(on_air_));
    const bool visible = ax > v.plot.x - 20.0f && ax < v.plot.x + v.plot.w + 20.0f &&
                         ay > v.plot.y - 20.0f && ay < v.plot.y + v.plot.h + 20.0f;
    // The station on air broadcasts: rings that swell with the music.
    if (visible)
    {
        for (int k = 0; k < 3 && !reduced_; ++k)
        {
            const float t = std::fmod(time * 0.55f + static_cast<float>(k) / 3.0f, 1.0f);
            list.ring(ax, ay, 10.0f + t * (70.0f + 60.0f * level_), 2.0f,
                      tone::live.with_alpha(0.5f * (1.0f - t) * (1.0f - t)));
        }
        list.circle(ax, ay, 12.0f + 14.0f * level_, tone::live.with_alpha(0.18f));
        list.circle(ax, ay, 5.5f, tone::live);
        list.circle(ax, ay, 2.5f, kWhite);
    }
    if (visible && on_air_ != focus_ && !station_.empty())
        draw_tag(canvas, ax, ay);
    if (on_air_ == focus_)
        return;
    // From the station on air to the country in focus: the signal's path,
    // an arc with a pulse running along it.
    const float bx = v.plot.cx() + atlas::wrap(pin_x_.value - v.cx) * v.unit;
    const float by = v.y(pin_y_.value);
    const float distance = std::hypot(bx - ax, by - ay);
    if (distance < 30.0f)
        return;
    const float mx = (ax + bx) * 0.5f;
    const float my = (ay + by) * 0.5f - std::min(300.0f, 40.0f + distance * 0.42f);
    constexpr int kSegments = 56;
    const float head = reduced_ ? -1.0f : std::fmod(time * 0.45f, 1.0f);
    float px = ax;
    float py = ay;
    for (int s = 1; s <= kSegments; ++s)
    {
        const float t = static_cast<float>(s) / kSegments;
        const float u = 1.0f - t;
        const float x = u * u * ax + 2.0f * u * t * mx + t * t * bx;
        const float y = u * u * ay + 2.0f * u * t * my + t * t * by;
        float alpha = 0.26f + 0.3f * t;
        float width = 2.5f;
        if (head >= 0.0f)
        {
            const float behind = head - t;
            if (behind >= 0.0f && behind < 0.18f)
            {
                const float k = 1.0f - behind / 0.18f;
                alpha += 0.75f * k * k;
                width += 2.0f * k;
            }
        }
        list.line(px, py, x, y, width, gfx::mix(tone::live, kCream, t).with_alpha(alpha));
        px = x;
        py = y;
    }
}

void WorldMap::draw_focus(ui::Canvas &canvas, const ui::Theme &theme, const View &v,
                          float time) const
{
    gfx::DrawList &list = canvas.list;
    const float x = v.plot.cx() + atlas::wrap(pin_x_.value - v.cx) * v.unit;
    const float y = v.y(pin_y_.value);
    const float glow = tween::clamp01(focus_glow_.value);
    // Radio waves leave the country in focus.
    for (int k = 0; k < 3 && !reduced_; ++k)
    {
        const float t = std::fmod(time * 0.42f + static_cast<float>(k) / 3.0f, 1.0f);
        list.ring(x, y, 18.0f + t * 120.0f, 2.5f,
                  kCream.with_alpha(0.42f * (1.0f - t) * (1.0f - t)));
    }
    list.circle(x, y, 26.0f, kCream.with_alpha(0.10f * glow));
    list.ring(x, y, 17.0f, 5.0f, Color::rgb(0x041019, 0.85f));
    list.ring(x, y, 16.0f + 3.0f * (1.0f - glow), 3.0f, kCream);
    list.circle(x, y, 5.5f, Color::rgb(0x041019));
    list.circle(x, y, 3.0f, kWhite);

    // The nameplate: the country and how much it broadcasts.
    const ui::Fonts &fonts = canvas.fonts;
    const std::string name = std::string(atlas::name(focus_));
    const float title = 26.0f;
    const float small = 18.0f;
    const float w =
        std::max(fonts.semibold.font->measure(name, title),
                 caption_.empty() ? 0.0f : fonts.regular.font->measure(caption_, small)) +
        36.0f;
    const float h = caption_.empty() ? 50.0f : 74.0f;
    const bool right = x + 30.0f + w < v.plot.x + v.plot.w - 12.0f;
    const float bx = std::clamp(right ? x + 30.0f : x - 30.0f - w, v.plot.x + 12.0f,
                                v.plot.x + v.plot.w - w - 12.0f);
    const float by = std::clamp(y - h * 0.5f, v.plot.y + 12.0f, v.plot.y + v.plot.h - h - 12.0f);
    const Rect plate{bx, by, w, h};
    list.push_opacity(glow);
    list.shadow(plate, 12.0f, 18.0f, Color::rgb(0x000000, 0.45f));
    list.bordered_rect(plate, 12.0f, Color::rgb(0x06131d, 0.92f), 1.5f, kCream.with_alpha(0.75f));
    list.line(right ? bx : bx + w, by + h * 0.5f, right ? x + 18.0f : x - 18.0f, y, 1.5f,
              kCream.with_alpha(0.6f));
    ui::text(list, fonts.semibold, name, bx + 18.0f, by + 34.0f, title, theme.text);
    if (!caption_.empty())
        ui::text(list, fonts.regular, caption_, bx + 18.0f, by + 60.0f, small, kCream);
    list.pop_opacity();
}

void WorldMap::draw_sweep(gfx::DrawList &list, const View &v, float time) const
{
    if (reduced_)
        return;
    // A slow scan across the airwaves, never brighter than a whisper.
    const float span = v.plot.w + 400.0f;
    const float x = v.plot.x - 200.0f + std::fmod(time * 120.0f, span);
    list.gradient_rect_h({x - 180.0f, v.plot.y, 180.0f, v.plot.h}, 0.0f, kGrid.with_alpha(0.0f),
                         kGrid.with_alpha(0.07f));
    list.rounded_rect({x, v.plot.y, 1.5f, v.plot.h}, 0.0f, kGrid.with_alpha(0.16f));
}

void WorldMap::draw_dial(ui::Canvas &canvas, const ui::Theme &theme, const View &v) const
{
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    const Rect dial{bounds_.x + 22.0f, bounds_.y + bounds_.h - kDial + 8.0f, bounds_.w - 44.0f,
                    kDial - 22.0f};
    list.bordered_rect(dial, 14.0f, Color::rgb(0x020910, 0.82f), 1.5f, kWhite.with_alpha(0.09f));
    // Longitude is the frequency: 120 degrees across, the needle on the camera.
    const float per = dial.w / 120.0f;
    const float centre = dial.cx();
    const float base = dial.y + dial.h - 24.0f;
    list.push_clip({dial.x + 4.0f, dial.y, dial.w - 8.0f, dial.h});
    const int from = static_cast<int>(std::floor(v.cx - 62.0f));
    const int to = static_cast<int>(std::ceil(v.cx + 62.0f));
    for (int d = from; d <= to; ++d)
    {
        const float x = centre + (static_cast<float>(d) - v.cx) * per;
        const int lon = static_cast<int>(atlas::wrap(static_cast<float>(d)));
        const bool major = lon % 30 == 0;
        const bool medium = lon % 10 == 0;
        if (!major && !medium && d % 2 != 0)
            continue;
        const float tall = major ? 20.0f : medium ? 12.0f : 6.0f;
        list.line(x, base - tall, x, base, major ? 2.0f : 1.2f,
                  kWhite.with_alpha(major    ? 0.5f
                                    : medium ? 0.28f
                                             : 0.14f));
        if (major)
        {
            char label[16];
            if (lon == 0 || lon == 180 || lon == -180)
                std::snprintf(label, sizeof(label), "%d\xC2\xB0", std::abs(lon));
            else
                std::snprintf(label, sizeof(label), "%d\xC2\xB0%c", std::abs(lon),
                              lon < 0 ? 'W' : 'E');
            ui::text(list, fonts.mono, label, x, base + 19.0f, 14.0f, theme.text_muted,
                     gfx::Align::center);
        }
    }
    // Every country on air marks the scale, as tall as it is loud.
    for (int i = 0; i < kCount; ++i)
    {
        const float h = heat(i);
        if (h <= 0.0f)
            continue;
        const float x = centre + atlas::wrap(atlas::longitude(i) - v.cx) * per;
        if (x < dial.x || x > dial.x + dial.w)
            continue;
        const float tall = 4.0f + 22.0f * h;
        list.rounded_rect({x - 1.5f, base - 26.0f - tall, 3.0f, tall}, 1.5f,
                          heat_color(h).with_alpha(i == focus_ ? 1.0f : 0.75f));
    }
    list.pop_clip();
    // The ends fade into the case, like a scale behind glass.
    const Color shade = Color::rgb(0x020910, 0.95f);
    list.gradient_rect_h({dial.x, dial.y + 2.0f, 90.0f, dial.h - 4.0f}, 12.0f, shade,
                         shade.with_alpha(0.0f));
    list.gradient_rect_h({dial.x + dial.w - 90.0f, dial.y + 2.0f, 90.0f, dial.h - 4.0f}, 12.0f,
                         shade.with_alpha(0.0f), shade);
    // The needle.
    list.glow({centre - 2.0f, dial.y + 6.0f, 4.0f, dial.h - 12.0f}, 2.0f, 10.0f,
              kNeedle.with_alpha(0.5f));
    list.rounded_rect({centre - 1.5f, dial.y + 6.0f, 3.0f, dial.h - 12.0f}, 1.5f, kNeedle);
    list.triangle({centre - 7.0f, dial.y + 2.0f, 14.0f, 10.0f}, kNeedle, 0.0f, 3.14159265f);
}

void WorldMap::draw_hud(ui::Canvas &canvas, const ui::Theme &theme) const
{
    gfx::DrawList &list = canvas.list;
    const ui::Fonts &fonts = canvas.fonts;
    const float x = bounds_.x + 30.0f;
    const float y = bounds_.y + 44.0f;
    ui::text(list, fonts.semibold, "WORLD RADIO ATLAS", x, y, 16.0f, tone::teal, gfx::Align::left,
             4.0f);
    // The zoom, as a row of three with the one in use lit.
    float at = x;
    for (int i = 0; i < kZoomLevels; ++i)
    {
        const bool on = i == zoom_;
        const float w =
            ui::text(list, fonts.semibold, kZoomNames[i], at, y + 32.0f, 15.0f,
                     on ? theme.text : theme.text_muted.with_alpha(0.6f), gfx::Align::left, 2.5f);
        if (on)
            list.rounded_rect({at, y + 40.0f, w - 2.5f, 2.5f}, 1.25f, kCream);
        at += w + 20.0f;
    }
    // North, and where the focus is.
    const float nx = bounds_.x + bounds_.w - 46.0f;
    list.triangle({nx - 9.0f, bounds_.y + 22.0f, 18.0f, 24.0f}, kCream);
    ui::text(list, fonts.semibold, "N", nx, bounds_.y + 70.0f, 17.0f, theme.text_muted,
             gfx::Align::center);
    const float lat = atlas::latitude(focus_);
    const float lon = atlas::longitude(focus_);
    char where[64];
    std::snprintf(where, sizeof(where), "%.2f\xC2\xB0%c   %.2f\xC2\xB0%c", std::fabs(lat),
                  lat < 0.0f ? 'S' : 'N', std::fabs(lon), lon < 0.0f ? 'W' : 'E');
    const float line = bounds_.y + bounds_.h - kDial - 14.0f;
    ui::text(list, fonts.mono, where, bounds_.x + bounds_.w - 30.0f, line, 17.0f, kCream,
             gfx::Align::right);
    ui::text(list, fonts.regular, "Natural Earth \xC2\xB7 Radio Browser", x, line, 15.0f,
             theme.text_muted.with_alpha(0.7f));
    if (now_ != 0)
    {
        // The time the map is drawn for, under the compass.
        const long long day = ((now_ % 86400) + 86400) % 86400;
        char utc[32];
        std::snprintf(utc, sizeof(utc), "%02lld:%02lld UTC", day / 3600, day / 60 % 60);
        ui::text(list, fonts.mono, utc, nx, bounds_.y + 100.0f, 16.0f, kSun, gfx::Align::center);
    }
    if (morning_.value > 0.01f)
    {
        list.push_opacity(morning_.value);
        const char *label = "MORNING NOW";
        const float w = fonts.semibold.measure(label, 15.0f) + 2.5f * 11.0f + 58.0f;
        const Rect chip{x - 2.0f, y + 62.0f, w, 34.0f};
        list.bordered_rect(chip, 17.0f, Color::rgb(0x1a1204, 0.85f), 1.5f, kDawn.with_alpha(0.8f));
        list.circle(chip.x + 22.0f, chip.cy(), 7.0f, kDawn);
        ui::text(list, fonts.semibold, label, chip.x + 40.0f, chip.cy() + 5.5f, 15.0f, kDawn,
                 gfx::Align::left, 2.5f);
        ui::text(list, fonts.regular, "sunrise in the last four hours", chip.x + w + 14.0f,
                 chip.cy() + 6.0f, 17.0f, theme.text_muted);
        list.pop_opacity();
    }
}

void WorldMap::draw(ui::Canvas &canvas, const ui::Theme &theme) const
{
    gfx::DrawList &list = canvas.list;
    const View v = view();
    const float time = canvas.time;

    list.shadow(bounds_, 26.0f, 40.0f, Color::rgb(0x000000, 0.5f));
    list.gradient_rect(bounds_, 26.0f, kOceanTop, kOceanBottom);
    list.push_clip({bounds_.x + 2.0f, bounds_.y + 2.0f, bounds_.w - 4.0f, v.plot.h});
    // The sea catches a little light where the camera looks.
    list.circle(v.plot.cx(), v.plot.cy(), v.plot.h * 0.75f, kGrid.with_alpha(0.035f));
    list.circle(v.plot.cx(), v.plot.cy(), v.plot.h * 0.42f, kGrid.with_alpha(0.03f));

    // The graticule: meridians and parallels, finer as the camera comes down.
    const int step = zoom_ == 2 ? 10 : zoom_ == 1 ? 15 : 30;
    for (int lon = -180; lon < 180; lon += step)
    {
        const float gx = v.x(static_cast<float>(lon));
        list.line(gx, v.plot.y, gx, v.plot.y + v.plot.h, 1.0f, kGrid.with_alpha(0.07f));
    }
    for (int lat = -90 + step; lat < 90; lat += step)
    {
        const float gy = v.y(static_cast<float>(lat));
        list.line(v.plot.x, gy, v.plot.x + v.plot.w, gy, lat == 0 ? 1.6f : 1.0f,
                  kGrid.with_alpha(lat == 0 ? 0.14f : 0.07f));
    }

    draw_land(list, v);
    draw_night(list, v);
    draw_sun(list, v, time);
    draw_sweep(list, v, time);
    draw_lights(list, v, time);
    draw_signal(canvas, v, time);
    draw_focus(canvas, theme, v, time);

    // A lens: the edges of the map sink into the sea.
    const Color edge = kOceanBottom;
    list.gradient_rect_h({v.plot.x, v.plot.y, 110.0f, v.plot.h}, 0.0f, edge.with_alpha(0.85f),
                         edge.with_alpha(0.0f));
    list.gradient_rect_h({v.plot.x + v.plot.w - 110.0f, v.plot.y, 110.0f, v.plot.h}, 0.0f,
                         edge.with_alpha(0.0f), edge.with_alpha(0.85f));
    list.gradient_rect({v.plot.x, v.plot.y, v.plot.w, 120.0f}, 0.0f, kOceanTop.with_alpha(0.9f),
                       kOceanTop.with_alpha(0.0f));
    list.gradient_rect({v.plot.x, v.plot.y + v.plot.h - 70.0f, v.plot.w, 70.0f}, 0.0f,
                       kOceanBottom.with_alpha(0.0f), kOceanBottom.with_alpha(0.9f));
    list.pop_clip();

    draw_dial(canvas, theme, v);
    draw_hud(canvas, theme);
    list.bordered_rect(bounds_, 26.0f, kClear, 1.5f, kWhite.with_alpha(0.10f));
}

} // namespace radio
