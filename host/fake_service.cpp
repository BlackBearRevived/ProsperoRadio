// ProsperoRadio - A stand-in radio service for the host preview: made-up stations, no sound.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Everything the interface asks of the console (include/radio_service.hpp and
// src/app/platform.hpp), answered from a fixed, invented catalogue: the
// station names are generated, and the counts per country are only roughly
// the shape of Radio Browser's. Nothing here is real data.

#include "app/levels.hpp"
#include "app/platform.hpp"
#include "radio_service.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace
{

struct Place
{
    const char *code;
    const char *name;
    unsigned stations;
    const char *language;
    const char *cities; // comma-separated
};

// The made-up catalogue: how many stations each country has.
constexpr Place kPlaces[] = {
    {"US", "United States", 6800, "english", "New York,Chicago,Austin,Seattle,Nashville,Denver"},
    {"DE", "Germany", 3900, "german", "Berlin,Hamburg,Munich,Cologne,Leipzig"},
    {"FR", "France", 1950, "french", "Paris,Lyon,Marseille,Bordeaux,Lille"},
    {"RU", "Russia", 1650, "russian", "Moscow,Kazan,Novosibirsk,Samara"},
    {"GB", "United Kingdom", 1600, "english", "London,Manchester,Glasgow,Bristol,Leeds"},
    {"BR", "Brazil", 1520, "portuguese", "Sao Paulo,Rio,Recife,Curitiba,Salvador"},
    {"IT", "Italy", 1480, "italian", "Rome,Milan,Naples,Turin,Bologna"},
    {"ES", "Spain", 1310, "spanish", "Madrid,Barcelona,Valencia,Seville,Bilbao"},
    {"MX", "Mexico", 1120, "spanish", "Mexico City,Guadalajara,Monterrey,Puebla"},
    {"CA", "Canada", 1010, "english", "Toronto,Montreal,Vancouver,Calgary"},
    {"GR", "Greece", 930, "greek", "Athens,Thessaloniki,Patras,Heraklion"},
    {"NL", "The Netherlands", 900, "dutch", "Amsterdam,Rotterdam,Utrecht,Eindhoven"},
    {"AR", "Argentina", 820, "spanish", "Buenos Aires,Cordoba,Rosario,Mendoza"},
    {"PL", "Poland", 790, "polish", "Warsaw,Krakow,Gdansk,Wroclaw"},
    {"AU", "Australia", 720, "english", "Sydney,Melbourne,Brisbane,Perth"},
    {"TR", "Turkey", 650, "turkish", "Istanbul,Ankara,Izmir,Antalya"},
    {"CH", "Switzerland", 610, "german", "Zurich,Geneva,Basel,Bern"},
    {"IN", "India", 600, "hindi", "Mumbai,Delhi,Bengaluru,Chennai,Kolkata"},
    {"AT", "Austria", 520, "german", "Vienna,Graz,Salzburg,Linz"},
    {"BE", "Belgium", 500, "dutch", "Brussels,Antwerp,Ghent,Liege"},
    {"RO", "Romania", 480, "romanian", "Bucharest,Cluj,Iasi,Timisoara"},
    {"CO", "Colombia", 470, "spanish", "Bogota,Medellin,Cali,Barranquilla"},
    {"PT", "Portugal", 420, "portuguese", "Lisbon,Porto,Coimbra,Faro"},
    {"UA", "Ukraine", 410, "ukrainian", "Kyiv,Lviv,Odesa,Kharkiv"},
    {"CZ", "Czechia", 380, "czech", "Prague,Brno,Ostrava"},
    {"CL", "Chile", 360, "spanish", "Santiago,Valparaiso,Concepcion"},
    {"PE", "Peru", 330, "spanish", "Lima,Cusco,Arequipa"},
    {"JP", "Japan", 320, "japanese", "Tokyo,Osaka,Sapporo,Fukuoka,Kyoto"},
    {"ID", "Indonesia", 310, "indonesian", "Jakarta,Bandung,Surabaya,Bali"},
    {"HU", "Hungary", 290, "hungarian", "Budapest,Debrecen,Szeged"},
    {"SE", "Sweden", 280, "swedish", "Stockholm,Gothenburg,Malmo"},
    {"PH", "The Philippines", 270, "tagalog", "Manila,Cebu,Davao"},
    {"ZA", "South Africa", 260, "english", "Johannesburg,Cape Town,Durban"},
    {"CN", "China", 250, "chinese", "Beijing,Shanghai,Guangzhou,Chengdu"},
    {"RS", "Serbia", 240, "serbian", "Belgrade,Novi Sad,Nis"},
    {"DK", "Denmark", 220, "danish", "Copenhagen,Aarhus,Odense"},
    {"NO", "Norway", 210, "norwegian", "Oslo,Bergen,Trondheim"},
    {"SK", "Slovakia", 200, "slovak", "Bratislava,Kosice"},
    {"HR", "Croatia", 190, "croatian", "Zagreb,Split,Rijeka"},
    {"KR", "South Korea", 180, "korean", "Seoul,Busan,Incheon"},
    {"EC", "Ecuador", 170, "spanish", "Quito,Guayaquil,Cuenca"},
    {"VE", "Venezuela", 160, "spanish", "Caracas,Maracaibo,Valencia"},
    {"NG", "Nigeria", 150, "english", "Lagos,Abuja,Kano"},
    {"EG", "Egypt", 120, "arabic", "Cairo,Alexandria,Giza"},
    {"MA", "Morocco", 110, "arabic", "Casablanca,Rabat,Marrakesh"},
    {"NZ", "New Zealand", 105, "english", "Auckland,Wellington,Christchurch"},
    {"IE", "Ireland", 100, "english", "Dublin,Cork,Galway"},
    {"FI", "Finland", 95, "finnish", "Helsinki,Tampere,Turku"},
    {"TH", "Thailand", 90, "thai", "Bangkok,Chiang Mai,Phuket"},
    {"KE", "Kenya", 70, "swahili", "Nairobi,Mombasa"},
    {"VN", "Vietnam", 60, "vietnamese", "Hanoi,Ho Chi Minh City,Da Nang"},
    {"SA", "Saudi Arabia", 55, "arabic", "Riyadh,Jeddah"},
    {"CU", "Cuba", 50, "spanish", "Havana,Santiago de Cuba"},
    {"IS", "Iceland", 40, "icelandic", "Reykjavik,Akureyri"},
    {"GH", "Ghana", 38, "english", "Accra,Kumasi"},
    {"SN", "Senegal", 30, "french", "Dakar,Saint-Louis"},
    {"MN", "Mongolia", 18, "mongolian", "Ulaanbaatar"},
    {"MG", "Madagascar", 14, "malagasy", "Antananarivo"},
    {"FJ", "Fiji", 9, "english", "Suva"},
    {"GL", "Greenland", 6, "greenlandic", "Nuuk"},
};

constexpr const char *kPatterns[] = {"Radio %s",     "%s FM",       "%s Jazz Club", "Classic %s",
                                     "%s Hits",      "%s Talk",     "Rock %s",      "%s 24",
                                     "Lounge %s",    "%s News",     "Nova %s",      "%s Sound",
                                     "Retro %s",     "%s Electronic", "%s Folk",    "Metro %s"};
constexpr const char *kTags[] = {"pop,hits",    "jazz,smooth", "classical",  "rock,classic rock",
                                 "news,talk",   "electronic",  "folk,world", "lounge,chill"};

std::vector<std::string> split(const char *text)
{
    std::vector<std::string> out;
    std::string current;
    for (const char *c = text; *c != 0; ++c)
    {
        if (*c == ',')
        {
            out.push_back(current);
            current.clear();
        }
        else
            current += *c;
    }
    out.push_back(current);
    return out;
}

// Each country's stations, made up on demand, the most listened first. Only
// the first few of a country are ever looked at, so only those are made.
radio_station_t make_station(const Place &place, unsigned rank)
{
    radio_station_t s{};
    const std::vector<std::string> cities = split(place.cities);
    const std::string &city = cities[rank % cities.size()];
    const unsigned pattern = (rank * 7u + static_cast<unsigned>(place.code[0]) * 3u) %
                             static_cast<unsigned>(std::size(kPatterns));
    std::snprintf(s.name, sizeof(s.name), kPatterns[pattern], city.c_str());
    if (rank >= std::size(kPatterns))
    {
        const std::size_t length = std::strlen(s.name);
        std::snprintf(s.name + length, sizeof(s.name) - length, " %u", rank / 8 + 1);
    }
    std::snprintf(s.uuid, sizeof(s.uuid), "fixture-%s-%05u", place.code, rank);
    std::snprintf(s.url, sizeof(s.url), "http://stream.invalid/%s/%u", place.code, rank);
    std::snprintf(s.country, sizeof(s.country), "%s", place.name);
    std::snprintf(s.country_code, sizeof(s.country_code), "%s", place.code);
    std::snprintf(s.state, sizeof(s.state), "%s", city.c_str());
    std::snprintf(s.language, sizeof(s.language), "%s", place.language);
    std::snprintf(s.tags, sizeof(s.tags), "%s", kTags[(rank + pattern) % std::size(kTags)]);
    std::snprintf(s.codec, sizeof(s.codec), "%s", rank % 3 == 1 ? "AAC" : "MP3");
    s.bitrate = rank % 3 == 1 ? 96U : (rank % 2 == 0 ? 128U : 192U);
    s.click_count = static_cast<std::uint32_t>(place.stations * 40.0 / (1.0 + rank * 0.6));
    s.votes = s.click_count / 3U;
    s.click_trend = static_cast<int>(rank % 5) - 1;
    s.popular_rank = s.trending_rank = s.voted_rank = RADIO_RANK_NONE;
    return s;
}

struct State
{
    radio_station_t window[16]{};
    unsigned window_count = 0;
    radio_station_t playing{};
    bool has_playing = false;
    radio_playback_state_t playback = RADIO_PLAYBACK_STOPPED;
    std::vector<std::string> favorites;
    float time = 0.0f;
    // Live rewind, simulated: the ring fills twenty times faster than real
    // time, so a short tour shows minutes of it.
    float shift_capacity = 600.0f;
    float shift_stored = 0.0f;
    float shift_behind = 0.0f;
    bool shift_paused = false;
    unsigned clip_serial = 0;
    float clock = 0.0f;  // seconds of the tour, for the made-up wall clock
    float volume = 1.0f; // as the app last set it
} g;

unsigned catalogue_size()
{
    unsigned total = 0;
    for (const Place &place : kPlaces)
        total += place.stations;
    return total;
}

// A station from anywhere, the most listened first: the world's lists
// interleave the countries by how much they broadcast.
radio_station_t world_station(unsigned index)
{
    const unsigned places = static_cast<unsigned>(std::size(kPlaces));
    const unsigned place = (index * 5u + index / places) % 12u;
    return make_station(kPlaces[place], index / 12u);
}

} // namespace

// ---- the service ----

bool radio_service_init(void)
{
    return true;
}

void radio_service_shutdown(void) {}

void radio_service_get_status(radio_service_status_t *out)
{
    *out = {};
    out->catalog_state = RADIO_CATALOG_READY;
    out->playback_state = g.playback;
    out->catalog_generation = 1;
    out->catalog_size = catalogue_size();
    out->station_count = g.window_count;
    out->sample_rate = 48000;
    out->channels = 2;
}

bool radio_service_get_station(unsigned index, radio_station_t *out)
{
    if (index >= g.window_count)
        return false;
    *out = g.window[index];
    return true;
}

bool radio_service_query_page(const radio_catalog_query_t *query, radio_catalog_order_t,
                              bool favorites_only, unsigned offset, unsigned limit,
                              unsigned *out_total)
{
    g.window_count = 0;
    limit = std::min(limit, 16u);
    if (favorites_only)
    {
        *out_total = 0;
        return true;
    }
    if (query != nullptr && query->country_code[0] != '\0')
    {
        const Place *place = nullptr;
        for (const Place &p : kPlaces)
            if (std::strcmp(p.code, query->country_code) == 0)
                place = &p;
        *out_total = place != nullptr ? place->stations : 0U;
        for (unsigned i = 0; place != nullptr && i < limit && offset + i < place->stations; ++i)
            g.window[g.window_count++] = make_station(*place, offset + i);
        return true;
    }
    *out_total = catalogue_size();
    for (unsigned i = 0; i < limit; ++i)
        g.window[g.window_count++] = world_station(offset + i);
    return true;
}

bool radio_service_station_is_playing(unsigned index)
{
    return g.has_playing && index < g.window_count &&
           std::strcmp(g.window[index].uuid, g.playing.uuid) == 0;
}

bool radio_service_get_playing_station(radio_station_t *out)
{
    if (!g.has_playing)
        return false;
    *out = g.playing;
    return true;
}

unsigned radio_service_get_facet_count(radio_facet_kind_t kind)
{
    return kind == RADIO_FACET_COUNTRY ? static_cast<unsigned>(std::size(kPlaces))
                                       : static_cast<unsigned>(std::size(kTags));
}

bool radio_service_get_facet(radio_facet_kind_t kind, unsigned index, radio_facet_t *out)
{
    *out = {};
    if (kind == RADIO_FACET_COUNTRY)
    {
        if (index >= std::size(kPlaces))
            return false;
        std::snprintf(out->value, sizeof(out->value), "%s", kPlaces[index].code);
        std::snprintf(out->label, sizeof(out->label), "%s", kPlaces[index].name);
        out->station_count = kPlaces[index].stations;
        return true;
    }
    if (index >= std::size(kTags))
        return false;
    const std::string first = split(kTags[index])[0];
    std::snprintf(out->value, sizeof(out->value), "%s", first.c_str());
    std::snprintf(out->label, sizeof(out->label), "%s", first.c_str());
    out->station_count = 1000U - index * 90U;
    return true;
}

bool radio_service_is_favorite(const char *uuid)
{
    return std::find(g.favorites.begin(), g.favorites.end(), uuid) != g.favorites.end();
}

bool radio_service_toggle_favorite(unsigned index)
{
    if (index >= g.window_count)
        return false;
    const std::string uuid = g.window[index].uuid;
    const auto it = std::find(g.favorites.begin(), g.favorites.end(), uuid);
    if (it == g.favorites.end())
        g.favorites.push_back(uuid);
    else
        g.favorites.erase(it);
    return true;
}

bool radio_service_refresh(void)
{
    return true;
}

bool radio_service_search(const radio_catalog_query_t *)
{
    return true;
}

void radio_service_play(unsigned index)
{
    if (index >= g.window_count)
        return;
    g.playing = g.window[index];
    g.has_playing = true;
    g.playback = RADIO_PLAYBACK_PLAYING;
    g.shift_stored = 0.0f;
    g.shift_behind = 0.0f;
    g.shift_paused = false;
}

void radio_service_get_timeshift(radio_timeshift_status_t *out)
{
    *out = {};
    if (g.playback == RADIO_PLAYBACK_PLAYING)
    {
        const float step = 20.0f / 60.0f;
        g.shift_stored = std::min(g.shift_capacity, g.shift_stored + step);
        if (g.shift_paused)
            g.shift_behind = std::min(g.shift_stored, g.shift_behind + step);
    }
    out->capacity_seconds = g.shift_capacity;
    out->stored_seconds = g.shift_stored;
    out->behind_seconds = g.shift_behind;
    out->paused = g.shift_paused;
    out->clip_state = g.clip_serial != 0 ? RADIO_CLIP_SAVED : RADIO_CLIP_IDLE;
    out->clip_serial = g.clip_serial;
    std::snprintf(out->clip_path, sizeof(out->clip_path),
                  "/data/prosperoradio/clips/2026-12-11 21.30.00 %s.wav", g.playing.name);
}

void radio_service_set_timeshift_minutes(unsigned minutes)
{
    g.shift_capacity = static_cast<float>(minutes) * 60.0f;
}

void radio_service_timeshift_pause(bool paused)
{
    g.shift_paused = paused;
}

void radio_service_timeshift_seek(float seconds)
{
    g.shift_behind = std::clamp(g.shift_behind - seconds, 0.0f, g.shift_stored);
}

void radio_service_timeshift_go_live(void)
{
    g.shift_behind = 0.0f;
    g.shift_paused = false;
}

bool radio_service_save_clip(float)
{
    ++g.clip_serial;
    return true;
}

void radio_service_stop(void)
{
    g.playback = RADIO_PLAYBACK_STOPPED;
}

// Made-up songs, a new one every few seconds of the tour.
constexpr const char *kSongs[] = {
    "The Lanterns - Northern Lights",   "Mira Vale - Paper Boats",
    "Static Harbour - Long Way Home",   "Ochre & Ash - Slow Motion Summer",
    "Juno Park - Satellite Heart",      "The Velvet Tides - Midnight Ferry",
    "Kofi Mensah - Accra After Dark",   "Lumen Quartet - Blue Hour",
};

void radio_service_get_song(char *out, size_t capacity, unsigned *serial)
{
    if (g.playback != RADIO_PLAYBACK_PLAYING)
    {
        std::snprintf(out, capacity, "%s", "");
        *serial = 0;
        return;
    }
    const unsigned turn = static_cast<unsigned>(g.time / 6.0f);
    const unsigned seed = static_cast<unsigned>(g.playing.uuid[0]) + turn;
    std::snprintf(out, capacity, "%s", kSongs[seed % std::size(kSongs)]);
    *serial = 1 + seed;
}

// A history from the days before, so the screen has something to show.
bool radio_history_load(std::string *text)
{
    const long long now = static_cast<long long>(std::time(nullptr));
    const struct
    {
        long long ago;
        int liked;
        const char *uuid, *country, *station, *title;
    } kPast[] = {
        {40 * 60, 0, "fake-JP-0", "JP", "Tokyo Wave", "Hikari Sato - Neon Rain"},
        {55 * 60, 1, "fake-BR-1", "BR", "Rio Jazz Club", "Banda Mar - Sol de Janeiro"},
        {3 * 3600, 0, "fake-GB-0", "GB", "London Sound", "The Greys - Underground"},
        {5 * 3600, 1, "fake-FR-2", "FR", "Paris Electronic", "Lune Noire - Boulevard"},
        {8 * 3600, 0, "fake-DE-0", "DE", "Berlin Hits", "Kraftwerkstatt - Autobahn Nights"},
        {30 * 3600, 0, "fake-MX-3", "MX", "Mexico City Folk", "Los Cielos - Tierra Roja"},
        {50 * 3600, 1, "fake-SE-1", "SE", "Stockholm Talk", "Nordljus - Aurora"},
        {4 * 86400, 0, "fake-AU-0", "AU", "Sydney Rock", "Red Desert - Outback Highway"},
        {9 * 86400, 1, "fake-NG-2", "NG", "Lagos Afrobeat", "Ade Bello - Lagos Love"},
    };
    text->clear();
    for (const auto &past : kPast)
    {
        char line[256];
        std::snprintf(line, sizeof(line), "%lld\t%d\t%s\t%s\t%s\t%s\n", now - past.ago,
                      past.liked, past.uuid, past.country, past.station, past.title);
        *text += line;
    }
    return true;
}

bool radio_history_save(const std::string &)
{
    return true;
}

// ---- the platform ----

void radio_audio_configure(const radio_audio_settings_t &settings)
{
    g.volume = settings.volume;
}

// A made-up evening in Rome that runs twenty times as fast as the tour, so a
// wake-up set for 07:00 rings within it: 06:40 there at the start.
std::int64_t radio_clock_utc()
{
    constexpr std::int64_t kStart = 1797054000; // 2026-12-12 05:40 UTC
    g.clock += 1.0f / 60.0f;
    return kStart + static_cast<std::int64_t>(g.clock * 20.0f);
}

bool radio_clock_offset(int *minutes)
{
    *minutes = 60;
    return true;
}

void radio_audio_meter(float *left, float *right)
{
    *left = *right = 0.0f;
}

// A made-up spectrum that moves like music: a kick on the beat, a wash above.
bool radio_levels(float *bands, unsigned count)
{
    if (g.playback != RADIO_PLAYBACK_PLAYING || g.shift_paused)
        return false;
    g.time += 1.0f / 60.0f;
    const float beat = std::pow(std::max(0.0f, std::sin(g.time * 3.9f)), 6.0f);
    for (unsigned i = 0; i < count; ++i)
    {
        const float f = static_cast<float>(i) / static_cast<float>(count);
        const float wash = 0.35f + 0.25f * std::sin(g.time * (2.0f + 5.0f * f) + i * 1.7f);
        bands[i] = std::clamp((1.0f - f) * (0.4f + 0.6f * beat) + wash * (0.3f + 0.4f * f), 0.0f,
                              1.0f);
    }
    return true;
}

bool radio_catalog_initials(bool, unsigned counts[kInitialBuckets])
{
    for (int i = 0; i < kInitialBuckets; ++i)
        counts[i] = 0;
    return false;
}

bool radio_catalog_letter_starts(const radio_catalog_query_t *, radio_catalog_order_t, bool,
                                 unsigned starts[kInitialBuckets])
{
    for (int i = 0; i < kInitialBuckets; ++i)
        starts[i] = 0xffffffffu;
    return false;
}

void radio_update_check_start(const char *) {}
bool radio_update_take(radio_update_t *)
{
    return false;
}
bool radio_update_begin()
{
    return false;
}
radio_update_progress_t radio_update_poll()
{
    return {};
}
void radio_update_cancel() {}
bool radio_update_apply()
{
    return false;
}
void radio_update_finish() {}

bool radio_settings_load(std::string *)
{
    return false;
}
bool radio_settings_save(const std::string &)
{
    return true;
}
