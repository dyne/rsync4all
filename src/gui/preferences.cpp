// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#include "preferences.h"

#include <windows.h>
#include <shlobj.h>
#include <winrt/Windows.UI.ViewManagement.h>

#include <array>
#include <memory>
#include <string>
#include <string_view>

namespace desktop {
namespace {

constexpr wchar_t appearance[] = L"Appearance";
constexpr std::array<std::wstring_view, 3> themes{L"system", L"light", L"dark"};

} // namespace

std::filesystem::path preferences_path()
{
    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &local)))
        return {};
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(local, CoTaskMemFree);
    return std::filesystem::path(local) / "rsync4all" / "settings.ini";
}

Preferences load_preferences(const std::filesystem::path& path)
{
    Preferences preferences;
    if (path.empty())
        return preferences;

    wchar_t theme[16];
    GetPrivateProfileStringW(appearance, L"theme", L"system", theme,
        static_cast<DWORD>(std::size(theme)), path.c_str());
    for (std::size_t i = 0; i < themes.size(); ++i) {
        if (themes[i] == theme) {
            preferences.theme = static_cast<ThemeMode>(i);
            break;
        }
    }

    const auto size = GetPrivateProfileIntW(appearance, L"font_size", Preferences::default_font, path.c_str());
    if (size >= Preferences::min_font && size <= Preferences::max_font)
        preferences.font_size = static_cast<int>(size);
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

    std::wstring values = L"theme=";
    values += themes[static_cast<std::size_t>(preferences.theme)];
    values += L'\0';
    values += L"font_size=" + std::to_wstring(preferences.font_size);
    values += L'\0';
    return WritePrivateProfileSectionW(appearance, values.c_str(), path.c_str()) != FALSE;
}

bool system_dark_theme()
{
    using namespace winrt::Windows::UI::ViewManagement;
    try {
        const auto foreground = UISettings().GetColorValue(UIColorType::Foreground);
        return 5 * foreground.G + 2 * foreground.R + foreground.B > 8 * 128;
    } catch (const winrt::hresult_error&) {
        return false;
    }
}

} // namespace desktop
