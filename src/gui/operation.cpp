// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#include "operation-internal.h"

#include <utility>

namespace desktop {

void erase_secret_bytes(char* data, std::size_t size)
{
    volatile char* bytes = data;
    for (std::size_t i = 0; i < size; ++i)
        bytes[i] = 0;
}

void erase_secret(std::string& secret)
{
    erase_secret_bytes(secret.data(), secret.size());
    secret.clear();
}

/// Distinguish OpenSSH account passwords from key passphrases and other challenges.
bool ssh_account_password(std::string_view prompt)
{
    constexpr std::string_view suffix = "'s password: ";
    if (!prompt.ends_with(suffix))
        return false;
    const auto account = prompt.substr(0, prompt.size() - suffix.size());
    const auto at = account.rfind('@');
    return at != account.npos && at != 0 && at + 1 < account.size()
        && account.find_first_of(" \t\r\n") == account.npos;
}

/// Match login failures without treating filesystem permission errors as bad passwords.
bool password_rejected(unsigned exit_code, std::string_view error, bool ssh)
{
    if (exit_code == 0)
        return false;
    if (!ssh)
        return error.find("@ERROR: auth failed on module ") != error.npos;

    constexpr std::string_view denied = ": Permission denied (";
    for (auto start = error.find(denied); start != error.npos; start = error.find(denied, start + 1)) {
        const auto methods = error.substr(start + denied.size());
        const auto end = methods.find(").");
        if (end != methods.npos && end > 0 && methods.front() >= 'a' && methods.front() <= 'z'
            && methods.substr(0, end).find_first_not_of(
                "abcdefghijklmnopqrstuvwxyz0123456789-@.,") == methods.npos)
            return true;
    }
    return false;
}

std::vector<std::string> arguments(const Request& request, std::string ssh_command)
{
    const bool ssh = request.remote.transport == Transport::ssh;
    const bool modules = !ssh && request.directory.empty();
    std::vector<std::string> args{"--timeout=30"};
    if (ssh) {
        args.emplace_back("-e");
        args.push_back(std::move(ssh_command));
    } else {
        args.emplace_back("--contimeout=10");
    }
    if (!modules) {
        args.emplace_back("--secluded-args");
        args.emplace_back("--no-motd");
    }

    const std::string remote_dir = request.directory.empty() || request.directory.ends_with('/')
        ? request.directory : request.directory + '/';
    if (request.action == Action::browse) {
        args.emplace_back("--list-only");
        args.emplace_back("--");
        args.push_back(request.remote.operand(remote_dir));
    } else {
        args.insert(args.end(), {"-t", "--no-whole-file", "--partial-dir=.rsync-partial",
            "--info=progress2", "--outbuf=L", "--"});
#ifdef _WIN32
        const auto local_dir = utf8(request.local.generic_wstring());
#else
        const auto local_dir = request.local.generic_string();
#endif
        const auto remote_file = request.remote.operand(join_remote(request.directory, request.file));
        if (request.action == Action::download) {
            args.push_back(remote_file);
            args.push_back(local_dir.ends_with('/') ? local_dir : local_dir + '/');
        } else {
            args.push_back(local_dir + (local_dir.ends_with('/') ? "" : "/") + request.file);
            args.push_back(request.remote.operand(remote_dir));
        }
    }
    return args;
}

Operation::~Operation()
{
    cancel();
    if (worker_.joinable())
        worker_.join();
    if (answer_)
        erase_secret(answer_->secret);
    for (auto& entry : passwords_)
        erase_secret(entry.second);
}

void Operation::start(Request request)
{
    if (worker_.joinable())
        worker_.join();
    {
        std::scoped_lock lock(mutex_);
        state_ = {};
        state_.running = true;
        result_.reset();
    }
    stop_requested_ = false;
    worker_ = std::thread([this, request = std::move(request)] {
        Result result;
        try {
            bool retry_password = false;
            result = run(request, retry_password);
            if (retry_password && !stop_requested_)
                result = run(request, retry_password);
            else if (retry_password)
                result.cancelled = true;
        } catch (const std::exception& error) {
            result.error = error.what();
        }
        std::scoped_lock lock(mutex_);
        if (answer_) {
            erase_secret(answer_->secret);
            answer_.reset();
        }
        state_.prompt.reset();
        state_.running = false;
        result_ = std::move(result);
    });
}

OperationState Operation::state() const
{
    std::scoped_lock lock(mutex_);
    return state_;
}

std::optional<Result> Operation::take_result()
{
    std::scoped_lock lock(mutex_);
    return std::exchange(result_, std::nullopt);
}

void Operation::answer(bool accepted, std::string secret)
{
    std::scoped_lock lock(mutex_);
    if (state_.prompt && !answer_) {
        answer_ = Answer{accepted, secret};
        state_.prompt.reset();
    }
    erase_secret(secret);
}

std::optional<Operation::Answer> Operation::take_answer()
{
    std::scoped_lock lock(mutex_);
    auto answer = answer_;
    if (answer_) {
        erase_secret(answer_->secret);
        answer_.reset();
        state_.prompt.reset();
    }
    return answer;
}

void Operation::cancel()
{
    stop_requested_ = true;
}

} // namespace desktop
