// ProsperoRadio - Song history: what the stations played, and the songs liked.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "radio_history.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace radio
{

namespace
{

std::string lower(const std::string &text)
{
    std::string out = text;
    for (char &c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// Tabs and line breaks would break the file's lines.
std::string clean(const std::string &text)
{
    std::string out = text;
    for (char &c : out)
        if (c == '\t' || c == '\n' || c == '\r')
            c = ' ';
    return out;
}

} // namespace

bool SongHistory::add(std::int64_t time, const std::string &title, const std::string &station,
                      const std::string &uuid, const std::string &country)
{
    if (title.empty())
        return false;
    const std::string folded = lower(title);
    if (folded == lower(station) || folded == "unknown" || folded == "unknown - unknown")
        return false;
    // The station's previous title, sent again (a reconnect, a jingle between).
    for (const SongEntry &entry : entries_)
    {
        if (entry.uuid != uuid)
            continue;
        if (entry.title == title)
            return false;
        break;
    }
    SongEntry entry;
    entry.time = time;
    entry.title = clean(title);
    entry.station = clean(station);
    entry.uuid = clean(uuid);
    entry.country = clean(country);
    entries_.insert(entries_.begin(), std::move(entry));
    trim();
    return true;
}

void SongHistory::trim()
{
    // Past the limit the oldest song nobody liked goes.
    while (entries_.size() > kLimit)
    {
        auto it = std::find_if(entries_.rbegin(), entries_.rend(),
                               [](const SongEntry &entry) { return !entry.liked; });
        if (it == entries_.rend())
            break;
        entries_.erase(std::next(it).base());
    }
}

bool SongHistory::toggle_like(std::size_t index)
{
    if (index >= entries_.size())
        return false;
    entries_[index].liked = !entries_[index].liked;
    const bool liked = entries_[index].liked;
    trim();
    return liked;
}

std::size_t SongHistory::liked_count() const
{
    return static_cast<std::size_t>(std::count_if(
        entries_.begin(), entries_.end(), [](const SongEntry &entry) { return entry.liked; }));
}

int SongHistory::find(const std::string &title, const std::string &uuid) const
{
    for (std::size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].title == title && entries_[i].uuid == uuid)
            return static_cast<int>(i);
    return -1;
}

std::string SongHistory::serialize() const
{
    std::string out;
    for (const SongEntry &entry : entries_)
    {
        out += std::to_string(entry.time);
        out += entry.liked ? "\t1\t" : "\t0\t";
        out += entry.uuid + '\t' + entry.country + '\t' + entry.station + '\t' + entry.title + '\n';
    }
    return out;
}

void SongHistory::parse(const std::string &text)
{
    entries_.clear();
    std::size_t from = 0;
    while (from < text.size())
    {
        std::size_t to = text.find('\n', from);
        if (to == std::string::npos)
            to = text.size();
        const std::string line = text.substr(from, to - from);
        from = to + 1;
        std::vector<std::string> fields;
        std::size_t at = 0;
        for (int i = 0; i < 5; ++i)
        {
            const std::size_t tab = line.find('\t', at);
            if (tab == std::string::npos)
                break;
            fields.push_back(line.substr(at, tab - at));
            at = tab + 1;
        }
        if (fields.size() != 5U || at >= line.size())
            continue; // a damaged line is dropped, the others stay
        SongEntry entry;
        entry.time = std::strtoll(fields[0].c_str(), nullptr, 10);
        entry.liked = fields[1] == "1";
        entry.uuid = fields[2];
        entry.country = fields[3];
        entry.station = fields[4];
        entry.title = line.substr(at);
        entries_.push_back(std::move(entry));
    }
    trim();
}

void split_song(const std::string &full, std::string *artist, std::string *title)
{
    const std::size_t dash = full.find(" - ");
    if (dash == std::string::npos || dash == 0)
    {
        artist->clear();
        *title = full;
        return;
    }
    *artist = full.substr(0, dash);
    *title = full.substr(dash + 3);
    if (title->empty())
    {
        *title = *artist;
        artist->clear();
    }
}

std::string time_ago(std::int64_t then, std::int64_t now)
{
    const std::int64_t seconds = std::max<std::int64_t>(0, now - then);
    char text[32];
    if (seconds < 60)
        return "just now";
    if (seconds < 3600)
        std::snprintf(text, sizeof(text), "%d min ago", static_cast<int>(seconds / 60));
    else if (seconds < 86400)
        std::snprintf(text, sizeof(text), "%d h ago", static_cast<int>(seconds / 3600));
    else if (seconds < 2 * 86400)
        return "yesterday";
    else if (seconds < 14 * 86400)
        std::snprintf(text, sizeof(text), "%d days ago", static_cast<int>(seconds / 86400));
    else
        std::snprintf(text, sizeof(text), "%d weeks ago", static_cast<int>(seconds / (7 * 86400)));
    return text;
}

const char *time_section(std::int64_t then, std::int64_t now)
{
    const std::int64_t seconds = std::max<std::int64_t>(0, now - then);
    if (seconds < 3600)
        return "Last hour";
    if (seconds < 86400)
        return "Today";
    if (seconds < 7 * 86400)
        return "This week";
    return "Earlier";
}

} // namespace radio
