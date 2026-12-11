// ProsperoRadio - Native PlayStation 5 radio application.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "icy_metadata.hpp"

#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    const uint8_t * data;
    size_t size;
    size_t at;
    size_t chunk;
    size_t error_at;
} test_reader_t;

static int test_read(void * context, void * data, size_t size)
{
    auto *reader = static_cast<test_reader_t *>(context);
    if(reader->at == reader->error_at) return -77;
    if(reader->at == reader->size) return 0;
    size_t copy = size < reader->chunk ? size : reader->chunk;
    if(copy > reader->size - reader->at) copy = reader->size - reader->at;
    if(reader->error_at > reader->at && copy > reader->error_at - reader->at)
        copy = reader->error_at - reader->at;
    memcpy(data, reader->data + reader->at, copy);
    reader->at += copy;
    return (int)copy;
}

static size_t read_all(icy_metadata_reader_t * reader,
                       uint8_t * output, size_t capacity)
{
    size_t size = 0U;
    while(size < capacity) {
        const int received = icy_metadata_read(
            reader, output + size, capacity - size < 4U ? capacity - size : 4U);
        if(received == 0) break;
        assert(received > 0);
        size += (size_t)received;
    }
    return size;
}

int main(void)
{
    static const char headers[] =
        "HTTP/1.1 200 OK\r\nContent-Type: audio/mpeg\r\nIcY-MeTaInT:\t5 \r\n";
    assert(icy_metadata_interval_from_headers(headers, sizeof(headers) - 1U) == 5U);
    static const char absent[] = "X-Icy-Metaint: 5\r\n";
    static const char malformed[] = "icy-metaint: 5x\r\n";
    static const char overflow[] = "icy-metaint: 999999999999999999999999999999\r\n";
    assert(icy_metadata_interval_from_headers(absent, sizeof(absent) - 1U) == 0U);
    assert(icy_metadata_interval_from_headers(malformed, sizeof(malformed) - 1U) == 0U);
    assert(icy_metadata_interval_from_headers(overflow, sizeof(overflow) - 1U) == 0U);

    uint8_t stream[32U];
    memcpy(stream, "abcde", 5U);
    stream[5] = 1U;
    memset(stream + 6U, 'M', 16U);
    stream[9] = 0xffU;
    stream[10] = 0xfbU;
    memcpy(stream + 22U, "FGHIJ", 5U);
    stream[27] = 0U;
    memcpy(stream + 28U, "klmn", 4U);

    test_reader_t source = {stream, sizeof(stream), 0U, 3U, SIZE_MAX};
    icy_metadata_reader_t reader;
    icy_metadata_reader_init(&reader, test_read, &source, 5U);
    uint8_t output[14U];
    assert(read_all(&reader, output, sizeof(output)) == sizeof(output));
    assert(memcmp(output, "abcdeFGHIJklmn", sizeof(output)) == 0);

    source = (test_reader_t){stream, 8U, 0U, 8U, SIZE_MAX};
    icy_metadata_reader_init(&reader, test_read, &source, 5U);
    assert(icy_metadata_read(&reader, output, sizeof(output)) == 5);
    assert(icy_metadata_read(&reader, output, sizeof(output)) == 0);

    source = (test_reader_t){stream, sizeof(stream), 0U, 32U, 8U};
    icy_metadata_reader_init(&reader, test_read, &source, 5U);
    assert(icy_metadata_read(&reader, output, sizeof(output)) == 5);
    assert(icy_metadata_read(&reader, output, sizeof(output)) == -77);

    source = (test_reader_t){stream, sizeof(stream), 0U, 32U, SIZE_MAX};
    icy_metadata_reader_init(&reader, test_read, &source, 0U);
    assert(icy_metadata_read(&reader, output, 4U) == 4);
    assert(memcmp(output, stream, 4U) == 0);

    // Whole blocks reach the listener, and the audio around them is intact.
    static const char song[] = "StreamTitle='Daft Punk - One More Time';";
    uint8_t titled[5U + 1U + 48U + 5U];
    memcpy(titled, "abcde", 5U);
    titled[5] = 3U;
    memset(titled + 6U, 0, 48U);
    memcpy(titled + 6U, song, sizeof(song) - 1U);
    memcpy(titled + 54U, "FGHIJ", 5U);
    struct seen_t {
        char title[128];
        int blocks;
    } seen = {{0}, 0};
    source = (test_reader_t){titled, sizeof(titled), 0U, 7U, SIZE_MAX};
    icy_metadata_reader_init(&reader, test_read, &source, 5U);
    reader.on_metadata = [](void *context, const char *block, size_t size) {
        auto *into = static_cast<seen_t *>(context);
        ++into->blocks;
        icy_stream_title(block, size, into->title, sizeof(into->title));
    };
    reader.metadata_context = &seen;
    assert(read_all(&reader, output, 10U) == 10U);
    assert(memcmp(output, "abcdeFGHIJ", 10U) == 0);
    assert(seen.blocks == 1);
    assert(strcmp(seen.title, "Daft Punk - One More Time") == 0);

    char title[64];
    static const char quote[] = "StreamTitle='Guns N' Roses - Don't Cry';StreamUrl='';";
    assert(icy_stream_title(quote, sizeof(quote) - 1U, title, sizeof(title)) > 0U);
    assert(strcmp(title, "Guns N' Roses - Don't Cry") == 0);
    static const char latin[] = "StreamTitle='Caf\xe9 del Mar';";
    assert(icy_stream_title(latin, sizeof(latin) - 1U, title, sizeof(title)) > 0U);
    assert(strcmp(title, "Caf\xc3\xa9 del Mar") == 0);
    static const char utf8[] = "StreamTitle='\xd0\x9a\xd0\xb8\xd0\xbd\xd0\xbe';";
    assert(icy_stream_title(utf8, sizeof(utf8) - 1U, title, sizeof(title)) == 8U);
    static const char gap[] = "StreamTitle=' - ';";
    assert(icy_stream_title(gap, sizeof(gap) - 1U, title, sizeof(title)) == 0U);
    static const char none[] = "StreamUrl='http://example.com';";
    assert(icy_stream_title(none, sizeof(none) - 1U, title, sizeof(title)) == 0U);
    static const char unterminated[] = "StreamTitle='Cut short";
    assert(icy_stream_title(unterminated, sizeof(unterminated) - 1U, title, sizeof(title)) > 0U);
    assert(strcmp(title, "Cut short") == 0);
    char tiny[4];
    assert(icy_stream_title(utf8, sizeof(utf8) - 1U, tiny, sizeof(tiny)) == 2U);
    return 0;
}
