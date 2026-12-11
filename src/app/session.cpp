// ProsperoRadio - What every screen shares: service state, playback and settings.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/session.hpp"

#include "app/draw.hpp"
#include "app/levels.hpp"
#include "app/platform.hpp"
#include "app/theme.hpp"
#include "radio_alarm.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <ctime>

namespace radio
{

Session::Session(const ui::Fonts &shared_fonts) : fonts(shared_fonts), theme(night_signal())
{
    toasts.style.theme = theme;
    // Under the status corner: there a toast covers artwork, never the list
    // the player is moving through.
    toasts.style.anchor = ui::ToastAnchor::top_right;
    toasts.style.frosted = true;
    toasts.style.margin = 24.0f;
    toasts.set_bounds({kMargin - 24.0f, 96.0f, gfx::kVirtualWidth - 2.0f * (kMargin - 24.0f),
                       gfx::kVirtualHeight - 192.0f});
}

void Session::load_settings()
{
    std::string text;
    if (radio_settings_load(&text))
    {
        // One "key=value" a line; what is missing or unknown keeps its default.
        std::size_t from = 0;
        while (from < text.size())
        {
            std::size_t to = text.find('\n', from);
            if (to == std::string::npos)
                to = text.size();
            const std::string line = text.substr(from, to - from);
            from = to + 1;
            const std::size_t equals = line.find('=');
            if (equals == std::string::npos)
                continue;
            const std::string key = line.substr(0, equals);
            const float value = std::strtof(line.c_str() + equals + 1, nullptr);
            if (key == "reduced_motion")
                settings.reduced_motion = value != 0.0f;
            else if (key == "interface_sounds")
                settings.interface_sounds = value != 0.0f;
            else if (key == "quiet_while_playing")
                settings.quiet_while_playing = value != 0.0f;
            else if (key == "volume")
                settings.volume = std::clamp(value, 0.0f, 1.0f);
            else if (key == "bass_db")
                settings.bass_db = std::clamp(value, -12.0f, 12.0f);
            else if (key == "treble_db")
                settings.treble_db = std::clamp(value, -12.0f, 12.0f);
            else if (key == "balance")
                settings.balance = std::clamp(value, -1.0f, 1.0f);
            else if (key == "mono")
                settings.mono = value != 0.0f;
            else if (key == "rewind_minutes")
                settings.rewind_minutes = std::clamp(static_cast<int>(value) / 10 * 10, 10, 30);
            else if (key == "sleep_fade_minutes")
                settings.sleep_fade_minutes = std::clamp(static_cast<int>(value), 1, 30);
            else if (key == "alarm_on")
                settings.alarm_on = value != 0.0f;
            else if (key == "alarm_hour")
                settings.alarm_hour = std::clamp(static_cast<int>(value), 0, 23);
            else if (key == "alarm_minute")
                settings.alarm_minute = std::clamp(static_cast<int>(value), 0, 59);
            else if (key == "alarm_uuid")
                settings.alarm_uuid = line.substr(equals + 1);
            else if (key == "alarm_name")
                settings.alarm_name = line.substr(equals + 1);
            else if (key == "alarm_country")
                settings.alarm_country = line.substr(equals + 1);
        }
    }
    apply_audio();
    std::string history;
    if (radio_history_load(&history))
        songs.parse(history);
}

void Session::save_settings() const
{
    char text[1024];
    // A name is one line: a newline in it would end the setting.
    const auto line = [](std::string value)
    {
        std::replace(value.begin(), value.end(), '\n', ' ');
        std::replace(value.begin(), value.end(), '\r', ' ');
        return value;
    };
    std::snprintf(text, sizeof(text),
                  "reduced_motion=%d\ninterface_sounds=%d\nquiet_while_playing=%d\n"
                  "volume=%.2f\nbass_db=%.0f\ntreble_db=%.0f\nbalance=%.2f\nmono=%d\n"
                  "sleep_fade_minutes=%d\nalarm_on=%d\nalarm_hour=%d\nalarm_minute=%d\n"
                  "alarm_uuid=%s\nalarm_name=%s\nalarm_country=%s\nrewind_minutes=%d\n",
                  settings.reduced_motion ? 1 : 0, settings.interface_sounds ? 1 : 0,
                  settings.quiet_while_playing ? 1 : 0, static_cast<double>(settings.volume),
                  static_cast<double>(settings.bass_db), static_cast<double>(settings.treble_db),
                  static_cast<double>(settings.balance), settings.mono ? 1 : 0,
                  settings.sleep_fade_minutes, settings.alarm_on ? 1 : 0, settings.alarm_hour,
                  settings.alarm_minute, line(settings.alarm_uuid).c_str(),
                  line(settings.alarm_name).c_str(), line(settings.alarm_country).c_str(),
                  settings.rewind_minutes);
    radio_settings_save(text);
}

void Session::apply_audio() const
{
    radio_audio_settings_t audio;
    audio.volume = settings.volume * volume_scale_;
    audio.bass_db = settings.bass_db;
    audio.treble_db = settings.treble_db;
    audio.balance = settings.balance;
    audio.mono = settings.mono;
    radio_audio_configure(audio);
    radio_service_set_timeshift_minutes(static_cast<unsigned>(settings.rewind_minutes));
}

bool Session::active() const
{
    return status.playback_state == RADIO_PLAYBACK_CONNECTING ||
           status.playback_state == RADIO_PLAYBACK_BUFFERING ||
           status.playback_state == RADIO_PLAYBACK_PLAYING ||
           status.playback_state == RADIO_PLAYBACK_STOPPING;
}

bool Session::is_current(const radio_station_t &station) const
{
    return has_playing && (active() || has_pending_) &&
           std::strcmp(playing.uuid, station.uuid) == 0;
}

void Session::load_facets()
{
    const auto load = [](radio_facet_kind_t kind, std::vector<radio_facet_t> &facets)
    {
        facets.clear();
        const unsigned count = radio_service_get_facet_count(kind);
        facets.reserve(count);
        for (unsigned i = 0; i < count; ++i)
        {
            radio_facet_t facet{};
            if (radio_service_get_facet(kind, i, &facet))
                facets.push_back(facet);
        }
    };
    load(RADIO_FACET_COUNTRY, countries);
    load(RADIO_FACET_GENRE, genres);
    load(RADIO_FACET_LANGUAGE, languages);
}

void Session::poll(float dt)
{
    clock += dt;
    update_clock();
    radio_service_get_status(&status);

    if (!polled_ || status.catalog_generation != last_generation_)
    {
        // The catalogue changed underneath: every page in memory may be stale.
        browse.invalidate();
        play_list_.invalidate();
        load_facets();
        ++revision;
        last_generation_ = status.catalog_generation;
    }
    if (polled_ && last_refreshing_ && !status.refreshing && !status.searching &&
        status.catalog_state == RADIO_CATALOG_READY)
    {
        toasts.push(ui::StatusKind::success, "Catalogue updated",
                    group_digits(status.catalog_size) + " stations");
    }
    last_refreshing_ = status.refreshing;

    // A station the app did not start (a restart found one playing).
    if (!has_playing && active() && radio_service_get_playing_station(&playing))
        has_playing = true;

    // The service plays one stream at a time and must have let go of it
    // before the next one starts.
    if (has_pending_ && (status.playback_state == RADIO_PLAYBACK_STOPPED ||
                         status.playback_state == RADIO_PLAYBACK_ERROR))
    {
        start_pending();
        radio_service_get_status(&status);
    }

    radio_service_get_timeshift(&shift);
    if (polled_ && shift.clip_serial != clip_serial_)
    {
        if (shift.clip_state == RADIO_CLIP_SAVED)
        {
            const char *slash = std::strrchr(shift.clip_path, '/');
            toasts.push(ui::StatusKind::success, "Clip saved",
                        slash != nullptr ? slash + 1 : shift.clip_path, 5.0f);
        }
        else
        {
            toasts.push(ui::StatusKind::danger, "The clip could not be saved",
                        "There may be no room left on the console.", 5.0f);
        }
    }
    clip_serial_ = shift.clip_serial;

    if (status.playback_state == RADIO_PLAYBACK_PLAYING)
        listening += dt;
    if (polled_ && status.playback_state == RADIO_PLAYBACK_ERROR &&
        last_state_ != RADIO_PLAYBACK_ERROR && has_playing)
    {
        char detail[160];
        std::snprintf(detail, sizeof(detail), "%s did not answer (%08x).", playing.name,
                      static_cast<unsigned>(status.error_code));
        toasts.push(ui::StatusKind::danger, "This station cannot be played", detail, 6.0f);
    }
    // A station that starts on its own (not by the wake-up) plays at full
    // volume again after a sleep timer took it down.
    if (status.playback_state == RADIO_PLAYBACK_PLAYING && last_state_ != RADIO_PLAYBACK_PLAYING &&
        !ringing && !sleeping())
        set_volume_scale(1.0f);
    last_state_ = status.playback_state;
    polled_ = true;

    poll_song(dt);
    update_sleep(dt);
    update_levels(dt);
}

std::int64_t Session::now()
{
    return static_cast<std::int64_t>(std::time(nullptr));
}

void Session::poll_song(float dt)
{
    char title[256];
    unsigned serial = 0;
    radio_service_get_song(title, sizeof(title), &serial);
    if (serial != song_serial_)
    {
        song_serial_ = serial;
        song = title;
        if (!song.empty() && has_playing &&
            songs.add(now(), song, playing.name, playing.uuid, playing.country_code))
            songs_changed();
    }
    // Written a moment after the last change, not at every title.
    if (songs_dirty_)
    {
        songs_wait_ += dt;
        if (songs_wait_ >= 2.0f)
        {
            radio_history_save(songs.serialize());
            songs_dirty_ = false;
        }
    }
}

void Session::songs_changed()
{
    ++songs_revision;
    songs_dirty_ = true;
    songs_wait_ = 0.0f;
}

int Session::song_entry() const
{
    if (song.empty() || !has_playing)
        return -1;
    return songs.find(song, playing.uuid);
}

bool Session::song_liked() const
{
    const int entry = song_entry();
    return entry >= 0 && songs.entries()[static_cast<std::size_t>(entry)].liked;
}

bool Session::toggle_like(std::size_t entry, ui::Feedback &feedback)
{
    if (entry >= songs.entries().size())
        return false;
    const bool liked = songs.toggle_like(entry);
    songs_changed();
    feedback.play(liked ? audio::Cue::select : audio::Cue::back);
    if (liked)
        feedback.rumble(0.3f, 0.05f);
    std::string artist, name;
    split_song(songs.entries()[entry].title, &artist, &name);
    toasts.push(liked ? ui::StatusKind::success : ui::StatusKind::info,
                liked ? "Song liked" : "Like removed", name, 2.5f);
    return liked;
}

void Session::update_clock()
{
    utc = radio_clock_utc();
    int offset = 0;
    offset_known = radio_clock_offset(&offset);
    utc_offset = offset_known ? offset : 0;
    if (!clock_fixed && offset_known)
        wall_clock(utc, utc_offset, &hour, &minute);
    // The time zone changed, or the clock was set: the ring moves with it.
    if (settings.alarm_on && alarm_at == 0)
        arm_alarm();
}

void Session::set_volume_scale(float scale)
{
    scale = std::clamp(scale, 0.0f, 1.0f);
    if (std::fabs(scale - volume_scale_) < 0.0005f)
        return;
    volume_scale_ = scale;
    apply_audio();
}

void Session::start_sleep(int minutes)
{
    sleep_left = static_cast<float>(std::max(1, minutes)) * 60.0f;
    slept = false;
}

void Session::cancel_sleep()
{
    sleep_left = 0.0f;
    if (!ringing)
        set_volume_scale(1.0f);
}

void Session::update_sleep(float dt)
{
    if (sleeping())
    {
        sleep_left = std::max(0.0f, sleep_left - dt);
        set_volume_scale(
            sleep_gain(sleep_left, static_cast<float>(settings.sleep_fade_minutes) * 60.0f));
        if (!sleeping())
        {
            // Silent already: stopping now is not heard.
            stop();
            slept = true;
            toasts.push(ui::StatusKind::info, "Good night", "The sleep timer stopped the radio.",
                        4.0f);
        }
    }
    if (settings.alarm_on && alarm_at != 0 && utc >= alarm_at)
        ring();
    if (ringing)
    {
        ring_time += dt;
        set_volume_scale(wake_gain(ring_time, 60.0f));
    }
}

void Session::arm_alarm()
{
    alarm_at = settings.alarm_on && utc != 0
                   ? next_alarm(utc, utc_offset, settings.alarm_hour, settings.alarm_minute)
                   : 0;
}

void Session::ring()
{
    ringing = true;
    ring_time = 0.0f;
    sleep_left = 0.0f;
    slept = false;
    // The next ring: the same time tomorrow.
    alarm_at = next_alarm(utc + 60, utc_offset, settings.alarm_hour, settings.alarm_minute);
    set_volume_scale(wake_gain(0.0f, 60.0f));
    // The chosen station, looked up by name in its country and recognised by
    // its identity; failing that, the last station played.
    if (!settings.alarm_uuid.empty())
    {
        ListSpec spec;
        spec.view = View::discover;
        std::snprintf(spec.query.name, sizeof(spec.query.name), "%s", settings.alarm_name.c_str());
        std::snprintf(spec.query.country_code, sizeof(spec.query.country_code), "%s",
                      settings.alarm_country.c_str());
        wake_list_.set_spec(spec);
        for (unsigned i = 0; i < Catalog::kPageSize * 2U; ++i)
        {
            const radio_station_t *station = wake_list_.fetch(i);
            if (station == nullptr)
                break;
            if (settings.alarm_uuid == station->uuid)
            {
                play(wake_list_, i);
                return;
            }
        }
    }
    if (has_playing && !active())
    {
        resume();
        return;
    }
    toasts.push(ui::StatusKind::warning, "The wake-up station was not found",
                "Choose it again in Sleep and wake-up.", 5.0f);
}

void Session::snooze(int minutes)
{
    ringing = false;
    stop();
    set_volume_scale(1.0f);
    alarm_at = utc + static_cast<std::int64_t>(minutes) * 60;
}

void Session::wake_up()
{
    ringing = false;
    set_volume_scale(1.0f);
}

bool Session::choose_alarm_station()
{
    if (!has_playing)
        return false;
    settings.alarm_uuid = playing.uuid;
    settings.alarm_name = playing.name;
    settings.alarm_country = playing.country_code;
    return true;
}

void Session::update_levels(float dt)
{
    float measured[kBands] = {};
    const bool live = on_air() && radio_levels(measured, kBands);
    float low = 0.0f;
    for (int i = 0; i < kBands; ++i)
    {
        const float wanted = live ? std::clamp(measured[i], 0.0f, 1.0f) : 0.0f;
        float &level = levels[static_cast<std::size_t>(i)];
        // Fast up, slow down: a bar jumps with a beat and then falls back.
        const float rate = wanted > level ? 30.0f : 7.0f;
        level += (wanted - level) * (1.0f - std::exp(-rate * dt));
        float &peak = peaks[static_cast<std::size_t>(i)];
        peak = std::max(level, peak - 0.7f * dt);
        if (i < 6)
            low += level;
    }
    energy = low / 6.0f;
}

void Session::play(const Catalog &list, unsigned index)
{
    const radio_station_t *station = list.peek(index);
    if (station == nullptr)
        return;
    pending_ = *station;
    has_pending_ = true;
    if (&list != &play_list_ && !same_spec(list.spec(), play_list_.spec()))
        play_list_.set_spec(list.spec());
    play_index_ = index;
    has_context_ = true;
    // The screens show the new station at once; the sound follows.
    playing = pending_;
    has_playing = true;
    listening = 0.0f;
    if (active())
        radio_service_stop();
}

void Session::start_pending()
{
    has_pending_ = false;
    int slot = play_list_.select(play_index_);
    const radio_station_t *found = slot >= 0 ? play_list_.peek(play_index_) : nullptr;
    if (found == nullptr || std::strcmp(found->uuid, pending_.uuid) != 0)
    {
        // The list moved under the station (a sync landed): look for it on
        // the page the service now holds.
        slot = -1;
        const unsigned first = play_index_ - play_index_ % Catalog::kPageSize;
        for (unsigned i = 0; i < Catalog::kPageSize; ++i)
        {
            const radio_station_t *other = play_list_.peek(first + i);
            if (other != nullptr && std::strcmp(other->uuid, pending_.uuid) == 0)
            {
                slot = static_cast<int>(i);
                play_index_ = first + i;
                break;
            }
        }
    }
    if (slot < 0)
    {
        toasts.push(ui::StatusKind::warning, "This station left the list",
                    "The catalogue changed. Pick it again from the list.");
        return;
    }
    radio_service_play(static_cast<unsigned>(slot));
}

void Session::stop()
{
    has_pending_ = false;
    if (active())
        radio_service_stop();
}

void Session::resume()
{
    if (!has_playing || active() || !has_context_)
        return;
    pending_ = playing;
    has_pending_ = true;
    listening = 0.0f;
}

bool Session::can_zap(int direction) const
{
    if (!has_context_ || !play_list_.known())
        return has_context_ && direction > 0;
    if (direction < 0)
        return play_index_ > 0;
    return play_index_ + 1 < play_list_.total();
}

void Session::zap(int direction)
{
    if (!can_zap(direction))
        return;
    const unsigned target = direction < 0 ? play_index_ - 1 : play_index_ + 1;
    if (play_list_.fetch(target) != nullptr)
        play(play_list_, target);
}

bool Session::toggle_favorite(Catalog &list, unsigned index, ui::Feedback &feedback)
{
    const int slot = list.select(index);
    const radio_station_t *station = slot >= 0 ? list.peek(index) : nullptr;
    if (station == nullptr)
        return false;
    const radio_station_t copy = *station;
    radio_service_toggle_favorite(static_cast<unsigned>(slot));
    const bool now = radio_service_is_favorite(copy.uuid);
    feedback.play(now ? audio::Cue::favorite_on : audio::Cue::favorite_off);
    toasts.push(now ? ui::StatusKind::success : ui::StatusKind::info,
                now ? "Added to Favorites" : "Removed from Favorites", copy.name, 3.0f);
    // A list of favourites just changed its members; the others only a mark.
    if (browse.spec().view == View::favorites)
        browse.invalidate();
    else
        browse.refresh_favorites();
    if (play_list_.spec().view == View::favorites)
        play_list_.invalidate();
    else
        play_list_.refresh_favorites();
    return now;
}

} // namespace radio
