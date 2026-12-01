#pragma once

#include "browse.h"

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
    struct Answer {
        bool accepted;
        std::string secret;
    };

    std::optional<Answer> take_answer();
    Result run(const Request& request, std::stop_token stop);
    mutable std::mutex mutex_;
    OperationState state_;
    std::optional<Answer> answer_;
    std::optional<Result> result_;
    std::jthread worker_;
};

/// Handle the OpenSSH askpass subprocess invocation of the desktop executable.
std::optional<int> serve_ssh_prompt();

} // namespace desktop
