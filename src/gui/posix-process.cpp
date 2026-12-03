// Copyright (C) 2026 by Dyne.org
// SPDX-License-Identifier: GPL-3.0-or-later

#include "operation-internal.h"
#include "share-server.h"

#include <SDL3/SDL.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <utility>

extern char** environ;

namespace desktop {
namespace {

using namespace std::chrono_literals;
constexpr auto askpass_socket = "RSYNC4ALL_ASKPASS_SOCKET";
constexpr std::size_t prompt_limit = 16384;

[[noreturn]] void fail(const char* step, int error = errno)
{
    throw std::system_error(error, std::generic_category(), step);
}

void check(int error, const char* step)
{
    if (error != 0)
        fail(step, error);
}

class Fd {
public:
    explicit Fd(int value = -1) : value_(value) {}
    ~Fd() { reset(); }
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    int get() const { return value_; }
    explicit operator bool() const { return value_ >= 0; }
    void reset(int value = -1)
    {
        if (*this)
            close(value_);
        value_ = value;
    }

private:
    int value_;
};

void close_on_exec(const Fd& fd)
{
    if (fcntl(fd.get(), F_SETFD, FD_CLOEXEC) < 0)
        fail("Set close-on-exec");
}

void nonblocking(const Fd& fd)
{
    if (fcntl(fd.get(), F_SETFL, O_NONBLOCK) < 0)
        fail("Set nonblocking I/O");
}

struct Pipe {
    Pipe()
    {
        int fds[2];
        if (pipe(fds) < 0)
            fail("Create the rsync pipe");
        read.reset(fds[0]);
        write.reset(fds[1]);
        close_on_exec(read);
        close_on_exec(write);
    }

    Fd read, write;
};

void write_all(int fd, std::string_view bytes, const char* step = "Write the authentication response")
{
    while (!bytes.empty()) {
        const auto count = write(fd, bytes.data(), bytes.size());
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            fail(step);
        bytes.remove_prefix(static_cast<std::size_t>(count));
    }
}

// Return true at end of file, and bound each read pass to keep cancellation responsive.
bool drain(int fd, std::string& data, std::size_t limit = 256 * 1024)
{
    std::array<char, 8192> buffer;
    while (limit > 0) {
        const auto count = read(fd, buffer.data(), std::min(buffer.size(), limit));
        if (count < 0 && errno == EINTR)
            continue;
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return false;
        if (count < 0)
            fail("Read the rsync pipe");
        if (count == 0)
            return true;
        data.append(buffer.data(), static_cast<std::size_t>(count));
        limit -= static_cast<std::size_t>(count);
    }
    return false;
}

sockaddr_un socket_address(const std::string& path)
{
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    if (path.size() >= sizeof address.sun_path)
        throw std::runtime_error("The SSH prompt socket path is too long.");
    path.copy(address.sun_path, path.size());
    return address;
}

class PromptDirectory {
public:
    explicit PromptDirectory(bool enabled)
    {
        if (enabled && !mkdtemp(path_))
            fail("Create the private SSH prompt directory");
        if (!enabled)
            path_[0] = '\0';
    }
    ~PromptDirectory()
    {
        if (*path_) {
            unlink(socket_path().c_str());
            rmdir(path_);
        }
    }
    std::string socket_path() const { return std::string(path_) + "/prompt"; }

private:
    // Keep the address within sockaddr_un even when TMPDIR is a long path.
    char path_[sizeof "/tmp/rsync4all-XXXXXX"] = "/tmp/rsync4all-XXXXXX";
};

class SshPromptChannel {
public:
    explicit SshPromptChannel(bool enabled)
        : directory_(enabled), path(enabled ? directory_.socket_path() : "")
    {
        if (!enabled)
            return;
        server_.reset(socket(AF_UNIX, SOCK_STREAM, 0));
        if (!server_)
            fail("Create the SSH prompt socket");
        close_on_exec(server_);
        nonblocking(server_);
        const auto address = socket_address(path);
        if (bind(server_.get(), reinterpret_cast<const sockaddr*>(&address), sizeof address) < 0
                || listen(server_.get(), 1) < 0)
            fail("Listen for SSH prompts");
    }

    std::optional<Prompt> receive()
    {
        if (!server_ || pending())
            return std::nullopt;
        if (!client_) {
            const int accepted = accept(server_.get(), nullptr, nullptr);
            if (accepted < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
                return std::nullopt;
            if (accepted < 0)
                fail("Accept the SSH prompt");
            client_.reset(accepted);
            nonblocking(client_);
        }
        if (!drain(client_.get(), message_, prompt_limit + 1 - message_.size())) {
            if (message_.size() > prompt_limit)
                throw std::runtime_error("The SSH prompt is too long.");
            return std::nullopt;
        }
        if (message_.empty()) {
            client_.reset();
            return std::nullopt;
        }
        const char kind = message_[0];
        prompted_ = true;
        return Prompt{kind == 'C' ? PromptKind::trust : kind == 'I' ? PromptKind::notice
                                  : PromptKind::password, message_.substr(1)};
    }

    bool pending() const { return prompted_; }
    void respond(std::string_view secret)
    {
        write_all(client_.get(), "1");
        write_all(client_.get(), secret);
        client_.reset();
        prompted_ = false;
        message_.clear();
    }

private:
    PromptDirectory directory_;
    Fd server_, client_;
    std::string message_;
    bool prompted_ = false;

public:
    const std::string path;
};

class Child {
public:
    Child(const std::vector<std::string>& args, const std::vector<std::string>& env,
        const Fd& input, const Fd& output, const Fd& error)
    {
        const auto pointers = [](const std::vector<std::string>& strings) {
            std::vector<char*> result;
            for (const auto& entry : strings)
                result.push_back(const_cast<char*>(entry.c_str()));
            result.push_back(nullptr);
            return result;
        };
        auto argv = pointers(args);
        auto envp = pointers(env);
        posix_spawn_file_actions_t actions;
        posix_spawnattr_t attributes;
        check(posix_spawn_file_actions_init(&actions), "Initialize rsync file actions");
        try {
            check(posix_spawn_file_actions_adddup2(&actions, input.get(), STDIN_FILENO), "Set rsync stdin");
            check(posix_spawn_file_actions_adddup2(&actions, output.get(), STDOUT_FILENO), "Set rsync stdout");
            check(posix_spawn_file_actions_adddup2(&actions, error.get(), STDERR_FILENO), "Set rsync stderr");
            check(posix_spawnattr_init(&attributes), "Initialize rsync spawn attributes");
            try {
                sigset_t defaults;
                sigemptyset(&defaults);
                sigaddset(&defaults, SIGPIPE);
                sigaddset(&defaults, SIGINT);
                check(posix_spawnattr_setsigdefault(&attributes, &defaults), "Reset rsync signals");
                check(posix_spawnattr_setpgroup(&attributes, 0), "Create the rsync process group");
                check(posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGDEF),
                    "Configure the rsync process");
                check(posix_spawn(&pid_, argv[0], &actions, &attributes, argv.data(), envp.data()),
                    "Start rsync4all");
            } catch (...) {
                posix_spawnattr_destroy(&attributes);
                throw;
            }
            posix_spawnattr_destroy(&attributes);
        } catch (...) {
            posix_spawn_file_actions_destroy(&actions);
            throw;
        }
        posix_spawn_file_actions_destroy(&actions);
    }

    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;
    ~Child()
    {
        if (pid_ > 0) {
            kill(-pid_, SIGKILL);
            wait();
        }
    }

    void interrupt() const { kill(pid_, SIGINT); }

    void terminate() const { kill(-pid_, SIGTERM); }

    void wait()
    {
        if (pid_ <= 0)
            return;
        while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {}
        pid_ = -1;
    }

    // Keep the leader unreaped until its group has been stopped.
    bool has_exited() const
    {
        siginfo_t info{};
        while (waitid(P_PID, static_cast<id_t>(pid_), &info, WEXITED | WNOHANG | WNOWAIT) < 0) {
            if (errno != EINTR)
                fail("Read the share daemon status");
        }
        return info.si_pid != 0;
    }

    std::optional<unsigned> exit_code()
    {
        int status = 0;
        const auto result = waitpid(pid_, &status, WNOHANG);
        if (result == 0 || (result < 0 && errno == EINTR))
            return std::nullopt;
        if (result < 0)
            fail("Read the rsync exit status");
        pid_ = -1;
        return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }

private:
    pid_t pid_ = -1;
};

std::vector<std::string> child_environment(const SshPromptChannel& ssh, const std::filesystem::path& base)
{
    std::vector<std::string> result{"RSYNC4ALL_GUI=1"};
    constexpr std::string_view excluded[] = {"RSYNC4ALL_GUI", askpass_socket, "RSYNC_PASSWORD",
        "RSYNC_RSH", "RSYNC_PROTECT_ARGS", "RSYNC_OLD_ARGS", "RSYNC_ICONV",
        "SSH_ASKPASS", "SSH_ASKPASS_REQUIRE", "SSH_ASKPASS_PROMPT"};
    for (auto entry = environ; *entry; ++entry) {
        const std::string_view value(*entry);
        const auto name = value.substr(0, value.find('='));
        if (std::ranges::find(excluded, name) == std::end(excluded))
            result.emplace_back(value);
    }
    if (!ssh.path.empty()) {
        result.push_back(std::string(askpass_socket) + '=' + ssh.path);
        result.push_back("SSH_ASKPASS=" + (base / "rsync4all-gui").string());
        result.emplace_back("SSH_ASKPASS_REQUIRE=force");
    }
    return result;
}

constexpr std::string_view share_ready = "RSYNC4ALL SHARE READY\n";

std::vector<std::string> process_environment()
{
    std::vector<std::string> result;
    for (auto entry = environ; *entry; ++entry)
        result.emplace_back(*entry);
    return result;
}

std::filesystem::path binary_directory()
{
    const char* base = SDL_GetBasePath();
    if (!base)
        throw std::runtime_error("Could not locate the rsync4all installation.");
    return base;
}

void validate_share_endpoint(std::string_view address, int port)
{
    in_addr ipv4{};
    if (inet_pton(AF_INET, std::string(address).c_str(), &ipv4) != 1
            || ipv4.s_addr == htonl(INADDR_ANY))
        throw std::runtime_error("Choose a specific address for the share.");
    if (port < 1024 || port > 65535)
        throw std::runtime_error("Enter a port between 1024 and 65535.");
}

class ShareFiles {
public:
    ShareFiles()
    {
        if (!mkdtemp(directory_))
            fail("Create the private share directory");
    }
    ~ShareFiles()
    {
        std::error_code error;
        std::filesystem::remove_all(directory_, error);
    }
    ShareFiles(const ShareFiles&) = delete;
    ShareFiles& operator=(const ShareFiles&) = delete;
    std::string config() const { return std::string(directory_) + "/rsyncd.conf"; }
    std::string secrets() const { return std::string(directory_) + "/secrets"; }

private:
    char directory_[sizeof "/tmp/rsync4all-share-XXXXXX"] = "/tmp/rsync4all-share-XXXXXX";
};

struct SharePassword {
    std::array<char, share_password_capacity> bytes{};
    std::size_t size = 0;
    ~SharePassword() { erase_secret_bytes(bytes.data(), bytes.size()); }

    bool read_from_parent()
    {
        while (size < bytes.size()) {
            const auto count = read(STDIN_FILENO, bytes.data() + size, 1);
            if (count < 0 && errno == EINTR)
                continue;
            if (count < 0)
                fail("Read the share password");
            if (count == 0)
                return false;
            if (bytes[size] == '\n')
                return true;
            if (bytes[size] == '\r' || bytes[size] == '\0')
                throw std::runtime_error("The share password contains an invalid character.");
            ++size;
        }
        throw std::runtime_error("The share password is too long.");
    }
};

void write_share_files(const ShareFiles& files, std::string_view access, const SharePassword& password)
{
    const char* step = "Write the share configuration";
    const Fd config(open(files.config().c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
    if (!config)
        fail(step);
    write_all(config.get(), "[share]\npath = %RSYNC4ALL_SHARE_ROOT%\nuse chroot = no\n"
        "munge symlinks = yes\n", step);
    write_all(config.get(), access == "r" ? "read only = yes\n" : "read only = no\n", step);
    if (access == "w")
        write_all(config.get(), "write only = yes\nlist = no\nrefuse options = delete\n", step);

    if (password.size != 0) {
        write_all(config.get(), "auth users = share\nstrict modes = yes\n"
            "secrets file = %RSYNC4ALL_SHARE_SECRETS%\n", step);
        step = "Write the share password file";
        const Fd secrets(open(files.secrets().c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600));
        if (!secrets)
            fail(step);
        write_all(secrets.get(), "share:", step);
        write_all(secrets.get(), {password.bytes.data(), password.size}, step);
        write_all(secrets.get(), "\n", step);
    }
}

} // namespace

Result Operation::run(const Request& request, bool& retry_password)
{
    retry_password = false;
    const auto base = binary_directory();
    const bool uses_ssh = request.remote.transport == Transport::ssh;
    const bool transfer = request.action != Action::browse;
    std::string command = "/usr/bin/ssh -o StrictHostKeyChecking=ask -o BatchMode=no"
        " -o ConnectTimeout=10 -o NumberOfPasswordPrompts=1";
    if (!request.remote.port.empty())
        command += " -p " + request.remote.port;
    auto args = arguments(request, std::move(command));
    args.insert(args.begin(), (base / "rsync4all").string());

    SshPromptChannel ssh(uses_ssh);
    Pipe input, output, error;
    nonblocking(output.read);
    nonblocking(error.read);
    Child child(args, child_environment(ssh, base), input.read, output.write, error.write);
    input.read.reset();
    output.write.reset();
    error.write.reset();
    if (uses_ssh)
        input.write.reset();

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
        if (secret.size() >= prompt_limit - 1 || secret.find_first_of("\r\n") != secret.npos)
            throw std::runtime_error("The password is too long or contains a line break.");
        if (ssh.pending()) {
            ssh.respond(secret);
        } else {
            write_all(input.write.get(), secret);
            write_all(input.write.get(), "\n");
            input.write.reset();
        }
    };
    const auto prompt_user = [&](Prompt prompt, bool cacheable) {
        if (stop_requested_)
            return;
        if (cacheable) {
            PasswordKey key{request.remote.transport, request.remote.authority, request.remote.port,
                uses_ssh ? prompt.text : std::string{}};
            if (!replayed_key) {
                if (const auto saved = passwords_.find(key); saved != passwords_.end()) {
                    send_response(saved->second);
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
    const auto on_stdout = [&] {
        if (!transfer) {
            const bool eof = drain(output.read.get(), result.output);
            if (result.output.size() > 64 * 1024 * 1024)
                throw std::runtime_error("This remote directory listing exceeds 64 MiB.");
            return eof;
        }
        const bool eof = drain(output.read.get(), pending_output);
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
                state_.percent = static_cast<int>(std::min(percent, 100u));
                state_.bytes_received = std::max(state_.bytes_received, bytes);
            }
        }
        pending_output.erase(0, start);
        if (pending_output.size() > prompt_limit)
            pending_output.clear();
        return eof;
    };
    const auto on_stderr = [&] {
        const bool eof = drain(error.read.get(), result.error);
        constexpr std::string_view marker = "RSYNC4ALL PASSWORD\n";
        const auto position = result.error.find(marker);
        if (!uses_ssh && !daemon_password && position != result.error.npos) {
            result.error.erase(position, marker.size());
            daemon_password = true;
            prompt_user({PromptKind::password, "Rsync daemon password"}, true);
        }
        if (result.error.size() > prompt_limit)
            result.error.erase(0, result.error.size() - prompt_limit);
        return eof;
    };

    std::optional<std::chrono::steady_clock::time_point> deadline;
    while (true) {
        on_stdout();
        on_stderr();
        if (const auto code = child.exit_code()) {
            // A completed child cannot add output. Drain remaining buffered records.
            on_stdout();
            on_stderr();
            result.exit_code = *code;
            result.cancelled = deadline && *code != 0;
            if (*code == 0 && entered.key) {
                auto& saved = passwords_[*entered.key];
                erase_secret(saved);
                saved = entered.secret;
            } else if (replayed_key && !result.cancelled
                    && password_rejected(*code, result.error, uses_ssh)) {
                const auto saved = passwords_.find(*replayed_key);
                erase_secret(saved->second);
                passwords_.erase(saved);
                retry_password = true;
            }
            return result;
        }
        if (stop_requested_) {
            const auto now = std::chrono::steady_clock::now();
            if (!transfer || (deadline && now >= *deadline)) {
                result.cancelled = true;
                return result;
            }
            if (!deadline) {
                child.interrupt();
                deadline = now + 4s;
            }
        } else if (auto prompt = ssh.receive()) {
            const bool cacheable = prompt->kind == PromptKind::password && ssh_account_password(prompt->text);
            prompt_user(std::move(*prompt), cacheable);
        }
        if (auto answer = take_answer()) {
            try {
                if (!answer->accepted) {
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

struct ShareServer::Session {
    Session(const std::vector<std::string>& args, std::string_view password)
        : child(args, process_environment(), control.read, events.write, events.write)
    {
        control.read.reset();
        events.write.reset();
        try {
            nonblocking(events.read);
            write_all(control.write.get(), password);
            write_all(control.write.get(), "\n");
        } catch (...) {
            control.write.reset();
            child.wait();
            throw;
        }
    }

    ~Session()
    {
        control.write.reset();
        child.wait();
    }

    Pipe control, events;
    Child child;
    std::string log;
    const std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + 5s;
};

ShareServer::ShareServer() = default;
ShareServer::~ShareServer() = default;

void ShareServer::start(const ShareOptions& options, std::string_view password)
{
    if (session_)
        return;
    error_.clear();
    if (!options.folder.is_absolute())
        throw std::runtime_error("Enter the full path of a folder to share.");
    std::error_code error;
    const auto root = std::filesystem::canonical(options.folder, error);
    if (error || !std::filesystem::is_directory(root, error))
        throw std::runtime_error("Choose an existing folder you can access.");
    const int permissions = R_OK | X_OK | (options.access == ShareAccess::read_only ? 0 : W_OK);
    if (access(root.c_str(), permissions) < 0)
        fail("Access the share folder");
    if (root.native().size() >= 2048)
        throw std::runtime_error("The folder path is too long for the share daemon.");
    if (password.size() >= share_password_capacity || password.find_first_of("\r\n") != password.npos
            || password.find('\0') != password.npos)
        throw std::runtime_error("Enter a share password without line breaks.");
    validate_share_endpoint(options.address, options.port);

    const auto port = std::to_string(options.port);
    auto url = std::string(password.empty() ? "rsync://" : "rsync://share@")
        + options.address + ":" + port + "/share/";
    const auto access = options.access == ShareAccess::read_only ? "r"
        : options.access == ShareAccess::read_write ? "rw" : "w";
    const auto gui = (binary_directory() / "rsync4all-gui").string();
    const std::vector<std::string> args{gui, "--share-supervisor", root.native(), options.address, port, access};
    session_ = std::make_unique<Session>(args, password);
    state_ = ShareState::starting;
    url_ = std::move(url);
}

void ShareServer::stop()
{
    if (session_) {
        session_->control.write.reset();
        state_ = ShareState::stopping;
    }
}

void ShareServer::poll()
{
    if (!session_)
        return;
    auto& session = *session_;
    const auto collect = [&] {
        drain(session.events.read.get(), session.log, 8192);
        if (const auto ready = session.log.find(share_ready); ready != session.log.npos) {
            session.log.erase(ready, share_ready.size());
            if (state_ == ShareState::starting)
                state_ = ShareState::running;
        }
        if (session.log.size() > 8192)
            session.log.erase(0, session.log.size() - 8192);
    };
    collect();
    if (session.child.exit_code()) {
        collect();
        if (state_ != ShareState::stopping)
            error_ = session.log.empty() ? "The share daemon exited." : session.log;
        session_.reset();
        state_ = ShareState::stopped;
        url_.clear();
    } else if (state_ == ShareState::starting && std::chrono::steady_clock::now() >= session.deadline) {
        error_ = "The share daemon did not start listening. Check the selected address and port.";
        stop();
    }
}

std::vector<std::string> share_addresses()
{
    std::vector<std::string> result{"127.0.0.1"};
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) == 0) {
        const std::unique_ptr<ifaddrs, decltype(&freeifaddrs)> interfaces(list, freeifaddrs);
        for (auto* item = list; item; item = item->ifa_next) {
            if (!item->ifa_addr || item->ifa_addr->sa_family != AF_INET
                    || !(item->ifa_flags & IFF_UP) || (item->ifa_flags & IFF_LOOPBACK))
                continue;
            char address[INET_ADDRSTRLEN];
            const auto& ip = reinterpret_cast<const sockaddr_in*>(item->ifa_addr)->sin_addr;
            if (inet_ntop(AF_INET, &ip, address, sizeof address)
                    && std::find(result.begin(), result.end(), address) == result.end())
                result.emplace_back(address);
        }
    }
    return result;
}

int run_share_supervisor(int argc, char** argv)
{
    if (argc != 6)
        return 2;
    try {
        const std::string_view port(argv[4]), access(argv[5]);
        int number = 0;
        const auto [end, error] = std::from_chars(port.data(), port.data() + port.size(), number);
        if (error != std::errc{} || end != port.data() + port.size()
                || (access != "r" && access != "rw" && access != "w"))
            return 2;
        validate_share_endpoint(argv[3], number);
        ShareFiles files;
        {
            SharePassword password;
            if (!password.read_from_parent())
                return 0;
            write_share_files(files, access, password);
        }

        if (setenv("RSYNC4ALL_SHARE_ROOT", argv[2], 1)
                || setenv("RSYNC4ALL_SHARE_SECRETS", files.secrets().c_str(), 1)
                || setenv("RSYNC4ALL_SHARE_READY", "1", 1))
            fail("Set the share daemon environment");
        const auto daemon = (binary_directory() / "rsync4all").string();
        const std::vector<std::string> args{daemon, "--daemon", "--no-detach", "--ipv4",
            "--config=" + files.config(), std::string("--address=") + argv[3],
            "--port=" + std::string(port)};
        const Fd input(open("/dev/null", O_RDONLY | O_CLOEXEC));
        const Fd output(dup(STDOUT_FILENO));
        if (!input || !output)
            fail("Open the share daemon streams");
        close_on_exec(output);
        Child child(args, process_environment(), input, output, output);

        pollfd parent{STDIN_FILENO, POLLIN, 0};
        while (!child.has_exited()) {
            const int ready = ::poll(&parent, 1, 100);
            if (ready > 0) {
                child.terminate();
                std::this_thread::sleep_for(250ms);
                return 0;
            }
            if (ready < 0 && errno != EINTR)
                fail("Watch the share lifetime");
        }
        return 1;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}

std::optional<int> serve_ssh_prompt(int argc, char** argv)
{
    const char* path = std::getenv(askpass_socket);
    if (!path)
        return std::nullopt;
    if (argc != 2)
        return 1;
    try {
        const Fd socket_fd(socket(AF_UNIX, SOCK_STREAM, 0));
        const auto address = socket_address(path);
        if (!socket_fd
                || connect(socket_fd.get(), reinterpret_cast<const sockaddr*>(&address), sizeof address) < 0)
            return 1;
        std::string_view text(argv[1]);
        const char* hint_value = std::getenv("SSH_ASKPASS_PROMPT");
        const std::string_view hint = hint_value ? hint_value : "";
        const bool confirm = hint == "confirm" || (text.starts_with("The authenticity of host '")
            && text.find("Are you sure you want to continue connecting") != text.npos);
        if (text.size() >= prompt_limit)
            return 1;
        write_all(socket_fd.get(), confirm ? "C" : hint == "none" ? "I" : "P");
        write_all(socket_fd.get(), text);
        if (shutdown(socket_fd.get(), SHUT_WR) < 0)
            return 1;
        struct Response {
            std::string text;
            ~Response() { erase_secret(text); }
        } response;
        if (!drain(socket_fd.get(), response.text, prompt_limit) || !response.text.starts_with('1'))
            return 1;
        write_all(STDOUT_FILENO, confirm ? "yes" : std::string_view(response.text).substr(1));
        write_all(STDOUT_FILENO, "\n");
        return 0;
    } catch (...) {
        return 1;
    }
}

} // namespace desktop
