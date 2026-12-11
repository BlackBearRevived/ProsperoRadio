// ProsperoRadio - Where the song history is kept on the console.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/platform.hpp"
#include "core/save_file.hpp"
#include "radio_storage.hpp"

#include <string>

namespace
{

std::string history_path()
{
    return std::string(radio_storage_folder(RADIO_FOLDER_HISTORY)) + "/songs.tsv";
}

} // namespace

bool radio_history_load(std::string *text)
{
    // Four hundred lines of a few hundred bytes, with room to spare.
    return hui::save::read_file(history_path().c_str(), text, 512 * 1024);
}

bool radio_history_save(const std::string &text)
{
    return hui::save::write_atomic(history_path().c_str(), text).empty();
}
