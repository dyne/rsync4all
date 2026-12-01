// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace desktop {

enum class Kind { file, directory, module, other };
struct Entry {
    std::string name;
    Kind kind;
    std::uint64_t size = 0;
    std::chrono::sys_seconds modified{};
};

enum class Transport { ssh, daemon };
struct Remote {
    Transport transport = Transport::ssh;
    std::string authority;
    std::string port;
    std::string path;

    /// Build an rsync operand while keeping remote wildcard characters literal.
    std::string operand(std::string_view path) const;
};

Remote parse_remote(std::string_view address);
std::string join_remote(std::string_view directory, std::string_view name);
std::string parent_remote(std::string_view directory);
std::vector<Entry> list_local(const std::filesystem::path& directory);
std::vector<Entry> list_remote(std::string_view output, bool modules);
std::filesystem::path initial_directory();
std::string path_text(const std::filesystem::path& path);
std::filesystem::path path_from_text(std::string_view text);
bool local_filename(std::string_view name);
#ifdef _WIN32
std::string utf8(std::wstring_view text);
std::wstring wide(std::string_view text);
std::wstring exe_path();
#endif

} // namespace desktop
