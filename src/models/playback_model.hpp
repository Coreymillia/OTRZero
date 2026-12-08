#pragma once

#include "audio/stream_player.hpp"
#include "models/station.hpp"

#include <cstddef>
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
    int volume = 5;
    PlaybackState state = PlaybackState::Stopped;
    std::string message = "Ready.";
};

class PlaybackModel {
public:
    explicit PlaybackModel(std::vector<Station> stations = {});

    const Station& selectedStation() const;
    std::vector<Station> stations() const;

    std::size_t selectedIndex() const;
    void selectStation(std::size_t index);
    void selectNext();
    void selectPrevious();
    void togglePlayback();
    void stop();
    void setVolume(int volume);
    void setMuted(bool muted);

    void update();
    PlaybackSnapshot snapshot() const;

private:
    std::vector<Station> stations_;
    std::size_t selected_index_ = 0;
    PlaybackSnapshot snapshot_{};
    StreamPlayer player_;

    bool playSelectedStation();
    void updateMessage();
};

}  // namespace otr
