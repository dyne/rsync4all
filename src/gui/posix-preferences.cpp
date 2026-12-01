// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#include "preferences.h"

#include <array>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

namespace desktop {
namespace {

constexpr std::array<std::string_view, 3> themes{"system", "light", "dark"};

}

std::filesystem::path preferences_path()
{
    const char* home = std::getenv("HOME");
#ifdef __APPLE__
    const auto base = home && *home ? std::filesystem::path(home) / "Library/Application Support"
                                   : std::filesystem::path{};
#else
    const char* config = std::getenv("XDG_CONFIG_HOME");
    const auto config_path = config ? std::filesystem::path(config) : std::filesystem::path{};
    const auto base = config_path.is_absolute() ? config_path
        : home && *home ? std::filesystem::path(home) / ".config" : std::filesystem::path{};
#endif
    return base.empty() ? base : base / "rsync4all" / "settings.ini";
}

Preferences load_preferences(const std::filesystem::path& path)
{
    Preferences preferences;
    std::ifstream input(path);
    for (std::string line; std::getline(input, line);) {
        std::string_view value(line);
        if (value.starts_with("theme=")) {
            value.remove_prefix(6);
            for (std::size_t index = 0; index < themes.size(); ++index) {
                if (value == themes[index])
                    preferences.theme = static_cast<ThemeMode>(index);
            }
        } else if (value.starts_with("font_size=")) {
            value.remove_prefix(10);
            int size;
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), size);
            if (error == std::errc{} && end == value.data() + value.size()
                    && size >= Preferences::min_font && size <= Preferences::max_font)
                preferences.font_size = size;
        }
    }
    return preferences;
}

bool save_preferences(const std::filesystem::path& path, const Preferences& preferences)
{
    if (path.empty())
        return false;
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error)
        return false;
    std::ofstream output(path);
    output << "[Appearance]\ntheme=" << themes[static_cast<std::size_t>(preferences.theme)]
           << "\nfont_size=" << preferences.font_size << '\n';
    output.close();
    return static_cast<bool>(output);
}

} // namespace desktop
