#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace otr {

class StreamPlayer {
public:
    ~StreamPlayer();

    bool play(const std::string& url, int volume_percent, std::string& error_out);
    void stop();
    void poll();

    bool running() const noexcept;
    const std::string& currentUrl() const noexcept;
    int currentVolume() const noexcept;

private:
    std::string current_url_;
    int current_volume_percent_ = 50;
    bool running_ = false;
    int child_pid_ = -1;

    bool spawnPlayer(const std::string& url, int volume_percent, std::string& error_out);
    void reapChild(bool block);
};

}  // namespace otr
