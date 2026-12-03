// Copyright (C) 2026 by Dyne.org
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "browse.h"

#include <atomic>
#include <compare>
#include <map>
#include <mutex>
#include <thread>

namespace desktop {

enum class Action { browse, download, upload };
enum class PromptKind { password, trust, notice };
struct Prompt {
    PromptKind kind;
    std::string text;
};

struct Request {
    Action action;
    Remote remote;
    std::string directory;
    std::filesystem::path local;
    std::string file;
    bool refresh_after_upload = true;
};

struct OperationState {
    bool running = false;
    int percent = 0;
    std::uint64_t bytes_received = 0;
    std::optional<Prompt> prompt;
};

struct Result {
    unsigned exit_code = 1;
    std::string output;
    std::string error;
    bool cancelled = false;
};

/// Owns one rsync child, its credentials, pipes and worker thread.
class Operation {
public:
    ~Operation();
    void start(Request request);
    OperationState state() const;
    std::optional<Result> take_result();
    void answer(bool accepted, std::string secret = {});
    void cancel();

private:
    struct PasswordKey {
        Transport transport;
        std::string authority, port, ssh_prompt;
        auto operator<=>(const PasswordKey&) const = default;
    };

    struct Answer {
        bool accepted;
        std::string secret;
    };

    std::optional<Answer> take_answer();
    Result run(const Request& request, bool& retry_password);
    mutable std::mutex mutex_;
    OperationState state_;
    std::optional<Answer> answer_;
    std::optional<Result> result_;
    // Only the worker accesses passwords while a child is running.
    std::map<PasswordKey, std::string> passwords_;
    std::atomic_bool stop_requested_ = false;
    std::thread worker_;
};

/// Handle the OpenSSH askpass subprocess invocation of the desktop executable.
#ifdef _WIN32
std::optional<int> serve_ssh_prompt();
#else
std::optional<int> serve_ssh_prompt(int argc, char** argv);
#endif

} // namespace desktop
