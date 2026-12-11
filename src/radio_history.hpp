// ProsperoRadio - Song history: what the stations played, and the songs liked.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace radio
{

struct SongEntry
{
    std::int64_t time = 0; // seconds since 1970, when it was first heard
    std::string title;     // as the station sent it: "Artist - Title" as a rule
    std::string station;
    std::string uuid; // the station's
    std::string country;
    bool liked = false;
};

// The songs heard, newest first. A liked song is kept for good; the others
// give way, oldest first, past kLimit.
class SongHistory
{
  public:
    static constexpr std::size_t kLimit = 400;

    // A title a station now plays. Nothing is added for a repeat of the
    // station's previous title (a station resends it), a blank, or a title
    // that only names the station. Returns true when it was added.
    bool add(std::int64_t time, const std::string &title, const std::string &station,
             const std::string &uuid, const std::string &country);

    const std::vector<SongEntry> &entries() const
    {
        return entries_;
    }
    bool empty() const
    {
        return entries_.empty();
    }
    // Flips the mark of an entry; returns the new mark.
    bool toggle_like(std::size_t index);
    std::size_t liked_count() const;
    // The newest entry of a title on a station, or -1.
    int find(const std::string &title, const std::string &uuid) const;

    // One line an entry: time, liked, uuid, country, station, title, by tabs.
    std::string serialize() const;
    void parse(const std::string &text);

  private:
    void trim();
    std::vector<SongEntry> entries_;
};

// "Artist - Title" split at its first " - "; with none, all of it is the title.
void split_song(const std::string &full, std::string *artist, std::string *title);
// "just now", "4 min ago", "2 h ago", "yesterday", "5 days ago", "3 weeks ago".
std::string time_ago(std::int64_t then, std::int64_t now);
// The section an entry falls in: "Last hour", "Today", "This week", "Earlier".
const char *time_section(std::int64_t then, std::int64_t now);

} // namespace radio
