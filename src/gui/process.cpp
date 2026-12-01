// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#include "operation.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cwchar>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <utility>

namespace desktop {
namespace {

using namespace std::chrono_literals;
constexpr auto askpass_pipe = L"RSYNC4ALL_ASKPASS_PIPE";
constexpr auto cancel_handle = L"RSYNC4ALL_CANCEL_HANDLE";

class Handle {
public:
    explicit Handle(HANDLE handle = nullptr) : handle_(handle) {}
    ~Handle() { reset(); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    HANDLE get() const { return handle_; }
    HANDLE* out() { return &handle_; }
    explicit operator bool() const { return handle_ && handle_ != INVALID_HANDLE_VALUE; }
    void reset()
    {
        if (*this)
            CloseHandle(handle_);
        handle_ = nullptr;
    }

private:
    HANDLE handle_;
};

[[noreturn]] void fail(const char* step)
{
    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), step);
}

void erase_secret(std::string& secret)
{
    SecureZeroMemory(secret.data(), secret.size());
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

std::wstring env(std::wstring_view name)
{
    const std::wstring key(name);
    const DWORD size = GetEnvironmentVariableW(key.c_str(), nullptr, 0);
    if (!size)
        return {};
    std::wstring value(size, L'\0');
    value.resize(GetEnvironmentVariableW(key.c_str(), value.data(), size));
    return value;
}

std::wstring pipe_name()
{
    GUID guid{};
    if (FAILED(CoCreateGuid(&guid)))
        throw std::runtime_error("Could not create the SSH prompt channel.");
    wchar_t id[39];
    StringFromGUID2(guid, id, static_cast<int>(std::size(id)));
    return std::wstring(L"\\\\.\\pipe\\rsync4all-") + id;
}

std::vector<wchar_t> process_environment(std::wstring_view pipe, HANDLE event)
{
    std::vector<std::wstring> entries{L"RSYNC4ALL_GUI=1"};
    if (event)
        entries.push_back(std::wstring(cancel_handle) + L'='
            + std::to_wstring(reinterpret_cast<std::uintptr_t>(event)));
    if (!pipe.empty()) {
        entries.push_back(std::wstring(askpass_pipe) + L'=' + std::wstring(pipe));
        entries.push_back(L"SSH_ASKPASS=" + exe_path());
        entries.push_back(L"SSH_ASKPASS_REQUIRE=force");
    }
    const auto block = GetEnvironmentStringsW();
    if (!block)
        fail("Read the process environment");
    const auto free_block = [](wchar_t* pointer) { FreeEnvironmentStringsW(pointer); };
    const std::unique_ptr<wchar_t, decltype(free_block)> environment(block, free_block);
    for (auto p = block; *p; p += wcslen(p) + 1) {
        const std::wstring_view entry(p);
        const auto name = entry.substr(0, entry.find(L'=', 1));
        const std::wstring key(name);
        const auto replaced = [&](const wchar_t* excluded) { return _wcsicmp(key.c_str(), excluded) == 0; };
        constexpr const wchar_t* excluded[] = {L"RSYNC4ALL_GUI", askpass_pipe, cancel_handle, L"RSYNC_PASSWORD",
            L"RSYNC_RSH", L"RSYNC_PROTECT_ARGS", L"RSYNC_OLD_ARGS", L"RSYNC_ICONV",
            L"SSH_ASKPASS", L"SSH_ASKPASS_REQUIRE", L"SSH_ASKPASS_PROMPT"};
        if (!std::ranges::any_of(excluded, replaced))
            entries.emplace_back(entry);
    }
    std::ranges::sort(entries, [](const std::wstring& a, const std::wstring& b) {
        return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
    std::vector<wchar_t> result;
    for (const auto& entry : entries) {
        result.insert(result.end(), entry.begin(), entry.end());
        result.push_back(L'\0');
    }
    result.push_back(L'\0');
    return result;
}

/// Quote an argv element according to the Windows C runtime command-line rules.
std::wstring quote(std::wstring_view argument)
{
    std::wstring result = L"\"";
    std::size_t slashes = 0;
    for (auto c : argument) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        result.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        result += c;
        slashes = 0;
    }
    result.append(2 * slashes, L'\\');
    return result + L'"';
}

std::string ssh_command(const Remote& remote)
{
    std::wstring directory(MAX_PATH, L'\0');
    const auto count = GetSystemDirectoryW(directory.data(), static_cast<UINT>(directory.size()));
    if (!count || count >= directory.size())
        fail("Find Windows OpenSSH");
    directory.resize(count);
    const auto ssh = std::filesystem::path(directory) / "OpenSSH" / "ssh.exe";
    if (!std::filesystem::exists(ssh))
        throw std::runtime_error("Install the Windows OpenSSH Client optional feature to use SSH.");
    std::string command = "\"" + utf8(ssh.generic_wstring())
        + "\" -o StrictHostKeyChecking=ask -o BatchMode=no -o ConnectTimeout=10 -o NumberOfPasswordPrompts=1";
    if (!remote.port.empty())
        command += " -p " + remote.port;
    return command;
}

std::vector<std::string> arguments(const Request& request)
{
    const bool ssh = request.remote.transport == Transport::ssh;
    const bool modules = !ssh && request.directory.empty();
    std::vector<std::string> args{"--timeout=30"};
    if (ssh) {
        args.emplace_back("-e");
        args.push_back(ssh_command(request.remote));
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
        const auto local_dir = utf8(request.local.generic_wstring());
        const auto remote_file = request.remote.operand(join_remote(request.directory, request.file));
        if (request.action == Action::download) {
            args.push_back(remote_file);
            args.push_back(local_dir.ends_with('/') ? local_dir : local_dir + '/');
        } else {
            args.push_back(utf8((request.local / wide(request.file)).generic_wstring()));
            args.push_back(request.remote.operand(remote_dir));
        }
    }
    return args;
}

void make_pipe(Handle& read, Handle& write, bool input)
{
    SECURITY_ATTRIBUTES security{sizeof security, nullptr, TRUE};
    if (!CreatePipe(read.out(), write.out(), &security, 0))
        fail("Create the rsync pipe");
    if (!SetHandleInformation(input ? write.get() : read.get(), HANDLE_FLAG_INHERIT, 0))
        fail("Restrict inheritance of the rsync pipe");
}

void write_all(HANDLE handle, std::string_view bytes)
{
    while (!bytes.empty()) {
        DWORD written = 0;
        if (!WriteFile(handle, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)
            || !written)
            fail("Write the authentication response");
        bytes.remove_prefix(written);
    }
}

/// Drain only available bytes so cancellation and password prompts stay responsive.
std::string drain(HANDLE pipe)
{
    std::string data;
    std::array<char, 8192> buffer;
    for (DWORD waiting = 0; data.size() < 256 * 1024
         && PeekNamedPipe(pipe, nullptr, 0, nullptr, &waiting, nullptr) && waiting;) {
        DWORD count = 0;
        const auto size = (std::min)(waiting, static_cast<DWORD>(buffer.size()));
        if (!ReadFile(pipe, buffer.data(), size, &count, nullptr) || count == 0)
            break;
        data.append(buffer.data(), count);
    }
    return data;
}

class SshPromptChannel {
public:
    explicit SshPromptChannel(bool enabled)
        : name(enabled ? pipe_name() : std::wstring{})
        , server(enabled ? CreateNamedPipeW(name.c_str(),
              PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
              PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS,
              1, 16384, 16384, 0, nullptr) : nullptr)
    {
        if (enabled && !server)
            fail("Create the SSH prompt channel");
    }

    std::optional<Prompt> receive(HANDLE job)
    {
        if (!server || pending)
            return std::nullopt;
        if (!ConnectNamedPipe(server.get(), nullptr) && GetLastError() != ERROR_PIPE_CONNECTED)
            return std::nullopt;

        ULONG pid;
        BOOL owned = FALSE;
        if (!GetNamedPipeClientProcessId(server.get(), &pid))
            return std::nullopt;
        const Handle client(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
        if (client)
            IsProcessInJob(client.get(), job, &owned);
        if (!owned) {
            DisconnectNamedPipe(server.get());
            return std::nullopt;
        }

        std::array<char, 16384> buffer;
        DWORD count = 0;
        if (!ReadFile(server.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &count, nullptr)) {
            if (GetLastError() != ERROR_NO_DATA)
                DisconnectNamedPipe(server.get());
            return std::nullopt;
        }
        if (!count) {
            DisconnectNamedPipe(server.get());
            return std::nullopt;
        }
        pending = true;
        const auto kind = buffer[0] == 'C' ? PromptKind::trust
            : buffer[0] == 'I' ? PromptKind::notice : PromptKind::password;
        return Prompt{kind, std::string(buffer.data() + 1, count - 1)};
    }

    void respond(std::string_view secret)
    {
        // Leave the message in the pipe until the client consumes it and closes.
        // DisconnectNamedPipe would discard unread bytes.
        std::string response(1, '1');
        response += secret;
        try {
            write_all(server.get(), response);
        } catch (...) {
            erase_secret(response);
            throw;
        }
        erase_secret(response);
        pending = false;
        replied = true;
    }

    void recycle()
    {
        if (!replied)
            return;
        char probe;
        DWORD count = 0;
        if (!PeekNamedPipe(server.get(), &probe, 1, &count, nullptr, nullptr)) {
            DisconnectNamedPipe(server.get());
            replied = false;
        }
    }

    const std::wstring name;
    Handle server;
    bool pending = false;
    bool replied = false;
};

} // namespace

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
    worker_ = std::jthread([this, request = std::move(request)](std::stop_token stop) {
        Result result;
        try {
            bool retry_password = false;
            result = run(request, stop, retry_password);
            if (retry_password && !stop.stop_requested())
                result = run(request, stop, retry_password);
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
    worker_.request_stop();
}

Result Operation::run(const Request& request, std::stop_token stop, bool& retry_password)
{
    retry_password = false;
    const auto binary = std::filesystem::path(exe_path()).parent_path() / "rsync4all.exe";
    if (!std::filesystem::exists(binary))
        throw std::runtime_error("rsync4all.exe must be beside rsync4all-gui.exe.");
    std::wstring command = quote(binary.native());
    for (const auto& arg : arguments(request))
        command += L' ' + quote(wide(arg));

    SshPromptChannel ssh(request.remote.transport == Transport::ssh);
    SECURITY_ATTRIBUTES inheritable{sizeof inheritable, nullptr, TRUE};
    const bool transfer = request.action != Action::browse;
    const Handle cancelled(transfer ? CreateEventW(&inheritable, TRUE, FALSE, nullptr) : nullptr);
    if (transfer && !cancelled)
        fail("Create the transfer cancellation event");
    auto environment = process_environment(ssh.name, cancelled.get());

    Handle job(CreateJobObjectW(nullptr, nullptr));
    if (!job)
        fail("Create the rsync process job");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof limits))
        fail("Configure the rsync process job");

    Handle stdin_read, stdin_write, stdout_read, stdout_write, stderr_read, stderr_write;
    make_pipe(stdin_read, stdin_write, true);
    make_pipe(stdout_read, stdout_write, false);
    make_pipe(stderr_read, stderr_write, false);

    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<std::byte> storage(size);
    const auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(attributes, 1, 0, &size))
        fail("Initialize the rsync handle list");
    const auto destroy_attributes = [](LPPROC_THREAD_ATTRIBUTE_LIST value) {
        DeleteProcThreadAttributeList(value);
    };
    const std::unique_ptr<std::remove_pointer_t<LPPROC_THREAD_ATTRIBUTE_LIST>,
        decltype(destroy_attributes)> attribute_owner(attributes, destroy_attributes);
    HANDLE inherited[] = {stdin_read.get(), stdout_write.get(), stderr_write.get(), cancelled.get()};
    if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            inherited, sizeof(HANDLE) * (transfer ? 4 : 3), nullptr, nullptr))
        fail("Set the rsync handle list");

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof startup;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = inherited[0];
    startup.StartupInfo.hStdOutput = inherited[1];
    startup.StartupInfo.hStdError = inherited[2];
    startup.lpAttributeList = attributes;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(binary.c_str(), command.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
            environment.data(), nullptr, &startup.StartupInfo, &process))
        fail("Start rsync4all.exe");
    const Handle child(process.hProcess);
    const Handle thread(process.hThread);
    if (!AssignProcessToJobObject(job.get(), child.get())) {
        const auto error = GetLastError();
        TerminateProcess(child.get(), 1);
        SetLastError(error);
        fail("Track the rsync process");
    }
    if (ResumeThread(thread.get()) == DWORD(-1))
        fail("Run rsync4all.exe");
    stdout_write.reset();
    stderr_write.reset();
    stdin_read.reset();
    if (ssh.server)
        stdin_write.reset();

    Result result;
    std::string pending_output;
    bool daemon_password = false;
    std::optional<PasswordKey> prompt_key, replayed_key;
    struct EnteredPassword {
        std::optional<PasswordKey> key;
        std::string secret;
        ~EnteredPassword() { erase_secret(secret); }
    } entered;
    const auto send_response = [&](std::string_view secret) {
        if (ssh.pending) {
            ssh.respond(secret);
        } else {
            write_all(stdin_write.get(), secret);
            write_all(stdin_write.get(), "\n");
        }
    };
    const auto prompt_user = [&](Prompt prompt, bool cacheable) {
        if (stop.stop_requested())
            return;
        if (cacheable) {
            PasswordKey key{request.remote.transport, request.remote.authority, request.remote.port,
                ssh.server ? prompt.text : std::string{}};
            if (!replayed_key) {
                if (const auto password = passwords_.find(key); password != passwords_.end()) {
                    send_response(password->second);
                    replayed_key = std::move(key);
                    return;
                }
            }
            prompt_key = std::move(key);
        } else {
            prompt_key.reset();
        }
        std::scoped_lock lock(mutex_);
        state_.prompt = std::move(prompt);
    };
    std::optional<std::chrono::steady_clock::time_point> stop_deadline;
    const auto on_stdout = [&] {
        auto data = drain(stdout_read.get());
        if (request.action == Action::browse) {
            result.output += data;
            if (result.output.size() > 64 * 1024 * 1024)
                throw std::runtime_error("This remote directory listing exceeds 64 MiB.");
            return;
        }
        pending_output += data;
        std::size_t start = 0;
        for (auto end = pending_output.find('\n'); end != pending_output.npos;
             end = pending_output.find('\n', start)) {
            const std::string_view line(pending_output.data() + start, end - start);
            start = end + 1;
            if (!line.starts_with("RSYNC4ALL BYTES "))
                continue;
            unsigned percent;
            std::uint64_t bytes;
            std::istringstream fields{std::string(line.substr(16))};
            if (fields >> percent >> bytes) {
                std::scoped_lock lock(mutex_);
                state_.percent = static_cast<int>((std::min)(percent, 100u));
                state_.bytes_received = (std::max)(state_.bytes_received, bytes);
            }
        }
        pending_output.erase(0, start);
        if (pending_output.size() > 16384)
            pending_output.clear();
    };
    const auto on_stderr = [&] {
        result.error += drain(stderr_read.get());
        if (result.error.size() > 16384)
            result.error.erase(0, result.error.size() - 16384);
        constexpr std::string_view marker = "RSYNC4ALL PASSWORD";
        const auto position = result.error.find(marker);
        if (!ssh.server && !daemon_password && position != result.error.npos) {
            result.error.erase(position, marker.size());
            daemon_password = true;
            prompt_user({PromptKind::password, "Rsync daemon password"}, true);
        }
    };

    while (true) {
        on_stdout();
        on_stderr();
        if (WaitForSingleObject(child.get(), 0) == WAIT_OBJECT_0) {
            while (true) {
                DWORD waiting = 0;
                if (!PeekNamedPipe(stdout_read.get(), nullptr, 0, nullptr, &waiting, nullptr) || !waiting)
                    break;
                on_stdout();
            }
            on_stderr();
            DWORD code;
            if (!GetExitCodeProcess(child.get(), &code))
                fail("Read the rsync exit status");
            result.exit_code = code;
            result.cancelled = stop_deadline && code != 0;
            if (code == 0 && entered.key) {
                auto& saved = passwords_[*entered.key];
                erase_secret(saved);
                saved = entered.secret;
            } else if (replayed_key && !result.cancelled
                && password_rejected(code, result.error, static_cast<bool>(ssh.server))) {
                const auto saved = passwords_.find(*replayed_key);
                erase_secret(saved->second);
                passwords_.erase(saved);
                retry_password = true;
            }
            return result;
        }
        if (stop.stop_requested()) {
            const auto now = std::chrono::steady_clock::now();
            if (!transfer || (stop_deadline && now >= *stop_deadline)) {
                TerminateJobObject(job.get(), ERROR_CANCELLED);
                result.cancelled = true;
                return result;
            }
            if (!stop_deadline) {
                SetEvent(cancelled.get());
                stop_deadline = now + 4s;
            }
        }
        ssh.recycle();
        if (!ssh.replied) {
            if (auto prompt = ssh.receive(job.get())) {
                const bool cacheable = prompt->kind == PromptKind::password && ssh_account_password(prompt->text);
                prompt_user(std::move(*prompt), cacheable);
            }
        }
        if (auto answer = take_answer()) {
            try {
                if (!answer->accepted) {
                    TerminateJobObject(job.get(), ERROR_CANCELLED);
                    result.cancelled = true;
                    return result;
                }
                send_response(answer->secret);
                if (prompt_key) {
                    entered.key = std::exchange(prompt_key, std::nullopt);
                    erase_secret(entered.secret);
                    entered.secret = answer->secret;
                }
            } catch (...) {
                erase_secret(answer->secret);
                throw;
            }
            erase_secret(answer->secret);
        }
        std::this_thread::sleep_for(25ms);
    }
}

std::optional<int> serve_ssh_prompt()
{
    const auto name = env(askpass_pipe);
    if (name.empty())
        return std::nullopt;

    int argc = 0;
    const auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return 1;
    const std::unique_ptr<wchar_t*, decltype(&LocalFree)> argv_owner(argv, LocalFree);
    if (argc != 2)
        return 1;

    try {
        WaitNamedPipeW(name.c_str(), 3000);
        const Handle pipe(CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE,
            0, nullptr, OPEN_EXISTING, 0, nullptr));
        if (!pipe)
            return 1;
        const auto hint = env(L"SSH_ASKPASS_PROMPT");
        const auto text = utf8(argv[1]);
        // Some Windows OpenSSH versions omit the hint for the first host-key prompt.
        const bool confirm = hint == L"confirm"
            || (text.starts_with("The authenticity of host '")
                && text.find("Are you sure you want to continue connecting") != text.npos);
        const std::string message = std::string(1, confirm ? 'C' : hint == L"none" ? 'I' : 'P') + text;
        if (message.size() > 16384)
            return 1;
        write_all(pipe.get(), message);
        std::array<char, 16384> response{};
        DWORD count = 0;
        const bool accepted = ReadFile(pipe.get(), response.data(), static_cast<DWORD>(response.size()),
            &count, nullptr) && count > 0 && response[0] == '1';
        if (accepted) {
            const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
            if (confirm)
                write_all(output, "yes\n");
            else {
                try {
                    write_all(output, std::string_view(response.data() + 1, count - 1));
                } catch (...) {
                    SecureZeroMemory(response.data(), response.size());
                    throw;
                }
                write_all(output, "\n");
            }
        }
        SecureZeroMemory(response.data(), response.size());
        return accepted ? 0 : 1;
    } catch (...) {
        return 1;
    }
}

} // namespace desktop
