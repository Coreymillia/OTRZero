#pragma once

#include "audio/stream_player.hpp"
#include "models/station.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace otr {

enum class PlaybackState {
    Stopped,
    Playing,
    Paused,
    Error,
};

struct PlaybackSnapshot {
    std::size_t selected_index = 0;
    bool playing = false;
    bool muted = false;
    int volume = 50;
    bool volume_feedback_visible = false;
    PlaybackState state = PlaybackState::Stopped;
    std::string message = "Ready.";
};

class PlaybackModel {
public:
    explicit PlaybackModel(std::vector<Station> stations = {});

    const Station& selectedStation() const;
    std::vector<Station> stations() const;
    const std::string& customStreamUrl() const noexcept;

    std::size_t selectedIndex() const;
    void selectStation(std::size_t index);
    void selectNext();
    void selectPrevious();
    void togglePlayback();
    void stop();
    void setVolume(int volume);
    void setMuted(bool muted);
    void addCustomStation(std::string url);

    void update();
    PlaybackSnapshot snapshot() const;
    std::int32_t volumeStep() const noexcept;

private:
    std::vector<Station> base_stations_;
    std::vector<Station> custom_stations_;
    std::vector<Station> stations_;
    std::string custom_stream_url_;
    std::size_t selected_index_ = 0;
    PlaybackSnapshot snapshot_{};
    StreamPlayer player_;
    std::chrono::steady_clock::time_point volume_feedback_until_{};

    void rebuildStations();
    bool playSelectedStation();
    void updateMessage();
};

}  // namespace otr
