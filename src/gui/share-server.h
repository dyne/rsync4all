// Copyright (C) 2026 by Dyne.org
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace desktop {

enum class ShareAccess { read_only, read_write, blind_upload };
enum class ShareState { stopped, starting, running, stopping };

struct ShareOptions {
    std::filesystem::path folder;
    std::string address = "127.0.0.1";
    int port = 8873;
    ShareAccess access = ShareAccess::read_only;
};

inline constexpr auto share_password_capacity = 255;

class ShareServer {
public:
    ShareServer();
    ~ShareServer();
    void start(const ShareOptions& options, std::string_view password);
    void stop();
    void poll();

    ShareState state() const { return state_; }
    const std::string& url() const { return url_; }
    const std::string& error() const { return error_; }

private:
    struct Session;
    std::unique_ptr<Session> session_;
    ShareState state_ = ShareState::stopped;
    std::string url_;
    std::string error_;
};

std::vector<std::string> share_addresses();
int run_share_supervisor(int argc, char** argv);

} // namespace desktop
