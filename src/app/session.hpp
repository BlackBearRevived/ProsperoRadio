// ProsperoRadio - What every screen shares: service state, playback and settings.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "app/catalog.hpp"
#include "app/kit.hpp"
#include "radio_history.hpp"
#include "radio_service.hpp"
#include "ui/components/toast.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace radio
{

struct Settings
{
    bool reduced_motion = false;
    bool interface_sounds = true;
    bool quiet_while_playing = true; // no interface sounds over a station
    // The station's sound, shaped by the platform as it plays.
    float volume = 1.0f;    // 0..1
    float bass_db = 0.0f;   // -12..12
    float treble_db = 0.0f; // -12..12
    float balance = 0.0f;   // -1 left .. 1 right
    bool mono = false;
    // How far back live rewind reaches: 10, 20 or 30 minutes.
    int rewind_minutes = 10;
    // ---- sleep and wake-up ----
    int sleep_fade_minutes = 5; // the sleep timer's last minutes fade out
    bool alarm_on = false;
    int alarm_hour = 7;
    int alarm_minute = 0;
    // The station that wakes the listener, as it was chosen.
    std::string alarm_uuid;
    std::string alarm_name;
    std::string alarm_country;
};

// The one object the screens share. It polls the service once a frame, owns
// the list being browsed and the list being played from, and turns "play
// this" into the stop-then-start the service needs.
class Session
{
  public:
    static constexpr int kBands = 32;

    explicit Session(const ui::Fonts &fonts);

    const ui::Fonts &fonts;
    ui::Theme theme;
    Settings settings;
    // The app's own icon, a texture (assets/app-icon.rgba); 0 when it could
    // not be read, and the drawn mark stands in.
    std::uint32_t app_icon = 0;

    // ---- the service, as of this frame ----
    radio_service_status_t status{};
    // The station that is playing, connecting, or was playing last.
    radio_station_t playing{};
    bool has_playing = false;
    float listening = 0.0f; // seconds on air since it started
    // Live rewind: how much is kept, how far behind live, paused or not.
    radio_timeshift_status_t shift{};
    // Counts every change of the catalogue (a sync, a search that landed).
    unsigned revision = 0;
    std::vector<radio_facet_t> countries;
    std::vector<radio_facet_t> genres;
    std::vector<radio_facet_t> languages;

    // ---- lists ----
    Catalog browse; // what Home and Discover show

    // ---- the visualizer ----
    std::array<float, kBands> levels{};
    std::array<float, kBands> peaks{};
    float energy = 0.0f; // the low bands, for things that breathe with the bass

    // ---- shared presentation ----
    float clock = 0.0f; // free-running seconds
    int hour = -1;      // wall clock, when the platform knows it
    int minute = 0;
    bool clock_fixed = false; // the hour was set from outside (the PC preview)
    std::int64_t utc = 0;     // seconds since 1970, as of this frame
    int utc_offset = 0;       // the wall clock against UTC, in minutes
    bool offset_known = false;

    // ---- sleep timer ----
    // Seconds before the radio stops; 0 when no sleep timer runs. Its last
    // minutes fade out.
    float sleep_left = 0.0f;
    bool slept = false; // the sleep timer stopped the radio; cleared by a press
    bool sleeping() const
    {
        return sleep_left > 0.0f;
    }
    void start_sleep(int minutes);
    void cancel_sleep();

    // ---- wake-up ----
    std::int64_t alarm_at = 0; // the next time it rings (UTC); 0 when off
    bool ringing = false;
    float ring_time = 0.0f; // seconds since it rang
    // Sets the next ring from the settings (or none when they say off).
    void arm_alarm();
    void ring();
    void snooze(int minutes);
    void wake_up(); // the listener is up: the alarm stops ringing
    // The station playing now becomes the one that wakes.
    bool choose_alarm_station();
    ui::ToastStack toasts;

    // ---- songs ----
    // What the station says it plays now ("Artist - Title"); empty when it
    // names nothing.
    std::string song;
    SongHistory songs;
    unsigned songs_revision = 0; // counts every change of the history
    static std::int64_t now();   // seconds since 1970
    // The history entry of what plays now, or -1.
    int song_entry() const;
    bool song_liked() const;
    // Likes or unlikes a history entry, with its cue and toast.
    bool toggle_like(std::size_t entry, ui::Feedback &feedback);

    void poll(float dt);

    // The settings as the listener left them: read once at start, written
    // whenever they change. apply_audio() hands the sound to the platform.
    void load_settings();
    void save_settings() const;
    void apply_audio() const;

    // Behind the live edge, or paused.
    bool shifted() const
    {
        return shift.paused || shift.behind_seconds > 0.05f;
    }

    // Connecting, buffering, playing or stopping.
    bool active() const;
    bool on_air() const
    {
        return status.playback_state == RADIO_PLAYBACK_PLAYING;
    }
    // `station` is the one that is active right now.
    bool is_current(const radio_station_t &station) const;

    // Starts a station of a list, stopping what plays first when need be.
    void play(const Catalog &list, unsigned index);
    void stop();
    // Plays the last station again.
    void resume();
    // The neighbours of the playing station in the list it was started from.
    bool can_zap(int direction) const;
    void zap(int direction);
    const Catalog &play_list() const
    {
        return play_list_;
    }
    Catalog &play_list()
    {
        return play_list_;
    }
    unsigned play_index() const
    {
        return play_index_;
    }
    bool has_context() const
    {
        return has_context_;
    }

    // Flips the favourite mark of a station of a list, with its cue and its
    // toast. Returns the new state.
    bool toggle_favorite(Catalog &list, unsigned index, ui::Feedback &feedback);

  private:
    void load_facets();
    void start_pending();
    void update_levels(float dt);
    void poll_song(float dt);
    void songs_changed();
    void update_clock();
    void update_sleep(float dt);
    void set_volume_scale(float scale);

    Catalog play_list_;
    unsigned play_index_ = 0;
    bool has_context_ = false;
    radio_station_t pending_{};
    bool has_pending_ = false;
    bool polled_ = false;
    unsigned last_generation_ = 0;
    bool last_refreshing_ = false;
    radio_playback_state_t last_state_ = RADIO_PLAYBACK_STOPPED;
    unsigned clip_serial_ = 0;
    unsigned song_serial_ = ~0U;
    bool songs_dirty_ = false;
    float songs_wait_ = 0.0f;
    Catalog wake_list_;         // where the wake-up station is looked up
    float volume_scale_ = 1.0f; // the sleep fade and the wake-up's rise
};

} // namespace radio
