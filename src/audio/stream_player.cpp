#include "audio/stream_player.hpp"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

extern char** environ;

namespace otr {
namespace {

const char* logPath()
{
    return "/tmp/otrzero-ffplay.log";
}

std::string commandName()
{
    return "ffplay";
}

std::string escapeForLog(const std::string& value)
{
    std::string escaped;
    escaped.reserve(value.size());
    for (char ch : value) {
        if (ch == '\n' || ch == '\r' || ch == '\t') {
            escaped.push_back(' ');
        } else {
            escaped.push_back(ch);
        }
    }
    return escaped;
}

void appendLogLine(const std::string& text)
{
    const int fd = ::open(logPath(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) {
        return;
    }
    const ssize_t ignored = ::write(fd, text.data(), static_cast<ssize_t>(text.size()));
    (void)ignored;
    ::close(fd);
}

}  // namespace

StreamPlayer::~StreamPlayer() { stop(); }

bool StreamPlayer::play(const std::string& url, int volume_percent, std::string& error_out)
{
    stop();
    error_out.clear();

    if (url.empty()) {
        error_out = "Empty stream URL.";
        return false;
    }

    current_url_ = url;
    current_volume_percent_ = std::max(0, std::min(100, volume_percent));
    appendLogLine("\n=== ffplay session start ===\nurl: " + escapeForLog(current_url_) +
                  "\nvolume: " + std::to_string(current_volume_percent_) + "\n");
    if (!spawnPlayer(current_url_, current_volume_percent_, error_out)) {
        current_url_.clear();
        running_ = false;
        child_pid_ = -1;
        return false;
    }

    running_ = true;
    return true;
}

void StreamPlayer::stop()
{
    if (child_pid_ > 0) {
        ::kill(child_pid_, SIGTERM);
        reapChild(true);
        child_pid_ = -1;
    }
    running_ = false;
}

void StreamPlayer::poll()
{
    if (!running_ || child_pid_ <= 0) {
        return;
    }
    reapChild(false);
}

bool StreamPlayer::running() const noexcept { return running_; }

const std::string& StreamPlayer::currentUrl() const noexcept { return current_url_; }

int StreamPlayer::currentVolume() const noexcept { return current_volume_percent_; }

bool StreamPlayer::spawnPlayer(const std::string& url, int volume_percent, std::string& error_out)
{
    posix_spawn_file_actions_t actions;
    int spawn_error = posix_spawn_file_actions_init(&actions);
    const bool actions_initialized = spawn_error == 0;
    if (spawn_error == 0) {
        spawn_error = posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    }
    if (spawn_error == 0) {
        spawn_error = posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, logPath(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    }
    if (spawn_error == 0) {
        spawn_error = posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, logPath(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    }

    if (spawn_error != 0) {
        if (actions_initialized) {
            posix_spawn_file_actions_destroy(&actions);
        }
        error_out = std::string("spawn setup failed: ") + std::strerror(spawn_error);
        return false;
    }

    const std::string volume_text = std::to_string(volume_percent);
    std::vector<std::string> args_storage = {
        commandName(),
        "-nodisp",
        "-autoexit",
        "-hide_banner",
        "-loglevel",
        "info",
        "-volume",
        volume_text,
        "-i",
        url,
    };

    std::vector<char*> argv;
    argv.reserve(args_storage.size() + 1);
    for (auto& arg : args_storage) {
        argv.push_back(arg.data());
    }
    argv.push_back(nullptr);

    pid_t child = -1;
    spawn_error = ::posix_spawnp(&child, argv.front(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);

    if (spawn_error != 0) {
        error_out = commandName() + " spawn failed: " + std::strerror(spawn_error) +
                    " (url=" + escapeForLog(url) + ")";
        return false;
    }

    child_pid_ = static_cast<int>(child);
    return true;
}

void StreamPlayer::reapChild(bool block)
{
    if (child_pid_ <= 0) {
        return;
    }

    int status = 0;
    const int options = block ? 0 : WNOHANG;
    const pid_t result = ::waitpid(child_pid_, &status, options);
    if (result == 0 && !block) {
        return;
    }

    child_pid_ = -1;
    running_ = false;
}

}  // namespace otr
