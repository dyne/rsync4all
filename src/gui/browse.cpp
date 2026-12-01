// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#include "browse.h"

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#else
#include <sys/stat.h>
#include <cstdlib>
#endif

#include <algorithm>
#include <charconv>
#include <sstream>
#include <stdexcept>

namespace desktop {
namespace fs = std::filesystem;

#ifdef _WIN32
std::string utf8(std::wstring_view text)
{
    if (text.empty())
        return {};
    const auto size = static_cast<int>(text.size());
    const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
        text.data(), size, nullptr, 0, nullptr, nullptr);
    if (count == 0)
        throw std::runtime_error("A Windows path could not be read as UTF-8.");
    std::string result(count, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), size,
        result.data(), count, nullptr, nullptr);
    return result;
}

std::wstring wide(std::string_view text)
{
    if (text.empty())
        return {};
    const auto size = static_cast<int>(text.size());
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        text.data(), size, nullptr, 0);
    if (count == 0)
        throw std::runtime_error("The name is not valid UTF-8.");
    std::wstring result(count, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size,
        result.data(), count);
    return result;
}

std::wstring exe_path()
{
    std::wstring result(32768, L'\0');
    const auto count = GetModuleFileNameW(nullptr, result.data(), static_cast<DWORD>(result.size()));
    if (!count || count == result.size())
        throw std::runtime_error("Could not locate the rsync4all installation.");
    result.resize(count);
    return result;
}

fs::path initial_directory()
{
    PWSTR downloads = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, KF_FLAG_DEFAULT, nullptr, &downloads))) {
        fs::path directory(downloads);
        CoTaskMemFree(downloads);
        std::error_code error;
        if (fs::is_directory(directory, error))
            return directory;
    }
    return fs::current_path();
}
#else
fs::path initial_directory()
{
    if (const char* home = std::getenv("HOME"); home && *home) {
        std::error_code error;
        const auto downloads = fs::path(home) / "Downloads";
        if (fs::is_directory(downloads, error))
            return downloads;
        if (fs::is_directory(home, error))
            return home;
    }
    return fs::current_path();
}
#endif

std::string path_text(const fs::path& path)
{
#ifdef _WIN32
    return utf8(path.native());
#else
    return path.native();
#endif
}

fs::path path_from_text(std::string_view text)
{
#ifdef _WIN32
    return fs::path(wide(text));
#else
    return fs::path(text);
#endif
}

/// Escape only components subject to rsync's wildcard expansion.
static std::string literal_path(std::string_view path)
{
    std::string result;
    while (!path.empty()) {
        const auto end = path.find('/');
        const auto part = path.substr(0, end);
        const bool globbed = part.find_first_of("*?[") != std::string_view::npos;
        for (const char c : part) {
            if (globbed && (c == '\\' || c == '*' || c == '?' || c == '['))
                result += '\\';
            result += c;
        }
        if (end == std::string_view::npos)
            break;
        result += '/';
        path.remove_prefix(end + 1);
    }
    return result;
}

Remote parse_remote(std::string_view address)
{
    Remote remote;
    if (address.starts_with("rsync://")) {
        remote.transport = Transport::daemon;
        address.remove_prefix(8);
    } else if (address.starts_with("ssh://")) {
        address.remove_prefix(6);
    }
    const auto slash = address.find('/');
    const auto server = address.substr(0, slash);
    const auto at = server.rfind('@');
    const auto host_and_port = at == std::string_view::npos ? server : server.substr(at + 1);
    const auto user = at == std::string_view::npos ? std::string_view{} : server.substr(0, at);
    std::string_view host = host_and_port;
    auto port = std::string_view{};
    bool has_port = false;
    if (host.starts_with("[")) {
        const auto bracket = host.find(']');
        if (bracket == std::string_view::npos)
            throw std::runtime_error("Close the IPv6 address with ].");
        const auto tail = host.substr(bracket + 1);
        if (!tail.empty() && !tail.starts_with(":"))
            throw std::runtime_error("Put the port after the closing ].");
        host = host.substr(0, bracket + 1);
        has_port = !tail.empty();
        if (has_port)
            port = tail.substr(1);
    } else if (const auto colon = host.find(':'); colon != std::string_view::npos) {
        port = host.substr(colon + 1);
        host = host.substr(0, colon);
        has_port = true;
    }

    const auto hostname = host.starts_with("[") ? host.substr(1, host.size() - 2) : host;
    constexpr std::string_view names =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-";
    const auto valid = [](std::string_view name, std::string_view allowed) {
        return !name.empty() && !name.starts_with("-") && name.find_first_not_of(allowed) == name.npos;
    };
    if (!valid(hostname, host.starts_with("[") ?
            "0123456789abcdefABCDEF:." : names)
        || (at != server.npos && !valid(user, names)))
        throw std::runtime_error("Enter a host such as ssh://user@host or rsync://user@host/.");
    if (has_port) {
        unsigned number = 0;
        const auto [end, error] = std::from_chars(port.data(), port.data() + port.size(), number);
        if (port.empty() || error != std::errc{} || end != port.data() + port.size()
            || number == 0 || number > 65535)
            throw std::runtime_error("Enter a port between 1 and 65535.");
        remote.port = std::to_string(number);
    }

    remote.authority = at == server.npos ? std::string(host)
        : std::string(user) + "@" + std::string(host);
    if (slash == address.npos)
        remote.path = remote.transport == Transport::ssh ? "." : "";
    else
        remote.path = address.substr(slash + (remote.transport == Transport::daemon ? 1 : 0));
    if (remote.path.find_first_of("\r\n") != remote.path.npos)
        throw std::runtime_error("The address contains a line break.");
    while (remote.path.size() > 1 && remote.path.ends_with('/'))
        remote.path.pop_back();
    return remote;
}

std::string Remote::operand(std::string_view path) const
{
    if (transport == Transport::ssh)
        return authority + ':' + literal_path(path);
    const auto slash = path.find('/');
    const auto module = path.substr(0, slash);
    const auto directory = slash == path.npos ? std::string{} : literal_path(path.substr(slash));
    return "rsync://" + authority + (port.empty() ? "" : ':' + port) + '/'
        + std::string(module) + directory;
}

std::string join_remote(std::string_view directory, std::string_view name)
{
    return std::string(directory) + (directory.empty() || directory.ends_with('/') ? "" : "/")
        + std::string(name);
}

std::string parent_remote(std::string_view directory)
{
    const auto slash = directory.rfind('/');
    if (slash == directory.npos)
        return {};
    return std::string(directory.substr(0, slash == 0 ? 1 : slash));
}

static void sort_entries(std::vector<Entry>& entries)
{
    const auto is_file = [](Kind kind) { return kind == Kind::file || kind == Kind::other; };
    std::ranges::sort(entries, {}, [&](const Entry& entry) {
        return std::pair(is_file(entry.kind), std::string_view(entry.name));
    });
}

std::vector<Entry> list_local(const fs::path& directory)
{
    std::vector<Entry> entries;
    for (const auto& item : fs::directory_iterator(directory)) {
        Entry entry{path_text(item.path().filename()), Kind::other};
#ifdef _WIN32
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (GetFileAttributesExW(item.path().c_str(), GetFileExInfoStandard, &data)
            && !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            const auto date = (std::uint64_t{data.ftLastWriteTime.dwHighDateTime} << 32)
                | data.ftLastWriteTime.dwLowDateTime;
            // FILETIME counts 100 ns ticks from the start of 1601 UTC.
            entry.modified = std::chrono::sys_seconds(std::chrono::seconds(
                static_cast<std::int64_t>(date / 10'000'000) - 11'644'473'600));
            entry.kind = data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? Kind::directory : Kind::file;
            entry.size = (std::uint64_t{data.nFileSizeHigh} << 32) | data.nFileSizeLow;
        }
#else
        struct stat data{};
        if (lstat(item.path().c_str(), &data) == 0) {
            entry.modified = std::chrono::sys_seconds(std::chrono::seconds(data.st_mtime));
            if (S_ISDIR(data.st_mode))
                entry.kind = Kind::directory;
            else if (S_ISREG(data.st_mode)) {
                entry.kind = Kind::file;
                entry.size = static_cast<std::uint64_t>(data.st_size);
            }
        }
#endif
        entries.push_back(std::move(entry));
    }
    sort_entries(entries);
    return entries;
}

static std::optional<std::string> unhex(std::string_view encoded)
{
    if (encoded.empty() || encoded.size() % 2)
        return std::nullopt;
    std::string result;
    result.reserve(encoded.size() / 2);
    while (!encoded.empty()) {
        unsigned value = 0;
        const auto [end, error] = std::from_chars(encoded.data(), encoded.data() + 2, value, 16);
        if (error != std::errc{} || end != encoded.data() + 2 || value == 0)
            return std::nullopt;
        result += static_cast<char>(value);
        encoded.remove_prefix(2);
    }
    return result;
}

/// Retain exact remote names and Unix timestamps when reading the companion's output.
std::vector<Entry> list_remote(std::string_view output, bool modules)
{
    std::vector<Entry> entries;
    std::vector<Entry> bare_modules;
    for (std::string_view line; !output.empty();) {
        const auto end = output.find('\n');
        line = output.substr(0, end);
        output.remove_prefix(end == output.npos ? output.size() : end + 1);
        if (line.ends_with('\r'))
            line.remove_suffix(1);
        if (modules) {
            // The daemon sends a padded module name, then a tab and its comment.
            const auto tab = line.find('\t');
            if (tab == line.npos) {
                constexpr std::string_view bare_name =
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-";
                if (!line.empty() && line.find_first_not_of(bare_name) == line.npos)
                    bare_modules.push_back({std::string(line), Kind::module});
                continue;
            }
            auto name = line.substr(0, tab);
            while (name.ends_with(' '))
                name.remove_suffix(1);
            if (!name.empty() && !name.starts_with('@') && name.find('/') == name.npos
                && name.find_first_of("\t\r\n") == name.npos)
                entries.push_back({std::string(name), Kind::module});
        } else if (line.starts_with("RSYNC4ALL ITEM ")) {
            char type;
            std::uint64_t size;
            std::int64_t timestamp;
            std::string hex;
            std::istringstream fields{std::string(line.substr(15))};
            if (!(fields >> type >> size >> timestamp >> hex))
                continue;
            auto name = unhex(hex);
            if (!name || *name == "." || *name == ".." || name->find('/') != name->npos)
                continue;
            entries.push_back({std::move(*name), type == 'd' ? Kind::directory
                : type == 'f' ? Kind::file : Kind::other, size,
                std::chrono::sys_seconds(std::chrono::seconds(timestamp))});
        }
    }
    if (modules && entries.empty())
        entries = std::move(bare_modules);
    sort_entries(entries);
    return entries;
}

bool local_filename(std::string_view name)
{
#ifdef _WIN32
    if (name.empty() || name.ends_with('.') || name.ends_with(' ')
        || name.find_first_of("\\/:*?\"<>|") != name.npos
        || std::ranges::any_of(name, [](unsigned char c) { return c < 32; }))
        return false;
    try {
        const auto filename = wide(name);
        if (filename.size() > 255)
            return false;
        auto stem = filename.substr(0, filename.find(L'.'));
        while (stem.ends_with(L' '))
            stem.pop_back();
        if (!stem.empty())
            CharUpperBuffW(stem.data(), static_cast<DWORD>(stem.size()));
        return stem != L"CON" && stem != L"PRN" && stem != L"AUX" && stem != L"NUL"
            && stem != L"CONIN$" && stem != L"CONOUT$"
            && !(stem.size() == 4 && (stem.starts_with(L"COM") || stem.starts_with(L"LPT"))
                && std::wstring_view(L"123456789¹²³").find(stem[3]) != stem.npos);
    } catch (const std::runtime_error&) {
        return false;
    }
#else
    return !name.empty() && name != "." && name != ".."
        && name.find('/') == name.npos && name.find('\0') == name.npos;
#endif
}

} // namespace desktop
