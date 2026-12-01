// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>

namespace desktop {

enum class ThemeMode { system, light, dark };

struct Preferences {
    static constexpr int min_font = 12;
    static constexpr int default_font = 15;
    static constexpr int max_font = 20;

    ThemeMode theme = ThemeMode::system;
    int font_size = default_font;

    bool operator==(const Preferences&) const = default;
};

constexpr bool dark_theme(ThemeMode mode, bool system_dark)
{
    return mode == ThemeMode::dark || (mode == ThemeMode::system && system_dark);
}

std::filesystem::path preferences_path();
Preferences load_preferences(const std::filesystem::path& path);
bool save_preferences(const std::filesystem::path& path, const Preferences& preferences);

/// Read Windows' current app palette on the initialized UI thread.
#ifdef _WIN32
bool system_dark_theme();
#endif

} // namespace desktop
