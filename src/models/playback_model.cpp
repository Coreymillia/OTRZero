#include "models/playback_model.hpp"

#include <algorithm>
#include <utility>

namespace otr {
namespace {

std::size_t wrapIndex(std::size_t index, std::size_t size, int delta)
{
    if (size == 0) {
        return 0;
    }
    const long long next = static_cast<long long>(index) + delta;
    const long long wrapped = (next % static_cast<long long>(size) + static_cast<long long>(size)) %
                              static_cast<long long>(size);
    return static_cast<std::size_t>(wrapped);
}

}  // namespace

PlaybackModel::PlaybackModel(std::vector<Station> stations)
    : stations_(std::move(stations))
{
    if (stations_.empty()) {
        snapshot_.state = PlaybackState::Error;
        snapshot_.message = "No stations loaded.";
        return;
    }

    for (std::size_t index = 0; index < stations_.size(); ++index) {
        if (stations_[index].is_default) {
            selected_index_ = index;
            break;
        }
    }

    snapshot_.selected_index = selected_index_;
    updateMessage();
}

const Station& PlaybackModel::selectedStation() const
{
    static const Station kEmptyStation{};
    if (stations_.empty()) {
        return kEmptyStation;
    }
    return stations_[selected_index_];
}

std::size_t PlaybackModel::selectedIndex() const { return selected_index_; }

std::vector<Station> PlaybackModel::stations() const { return stations_; }

void PlaybackModel::selectStation(std::size_t index)
{
    if (stations_.empty()) {
        return;
    }
    if (index >= stations_.size()) {
        index = stations_.size() - 1;
    }
    selected_index_ = index;
    snapshot_.selected_index = selected_index_;
    if (snapshot_.playing) {
        (void)playSelectedStation();
    }
    updateMessage();
}

void PlaybackModel::selectNext()
{
    if (stations_.empty()) {
        return;
    }
    selected_index_ = wrapIndex(selected_index_, stations_.size(), 1);
    snapshot_.selected_index = selected_index_;
    if (snapshot_.playing) {
        (void)playSelectedStation();
    }
    updateMessage();
}

void PlaybackModel::selectPrevious()
{
    if (stations_.empty()) {
        return;
    }
    selected_index_ = wrapIndex(selected_index_, stations_.size(), -1);
    snapshot_.selected_index = selected_index_;
    if (snapshot_.playing) {
        (void)playSelectedStation();
    }
    updateMessage();
}

void PlaybackModel::togglePlayback()
{
    if (stations_.empty()) {
        snapshot_.state = PlaybackState::Error;
        snapshot_.message = "No stations loaded.";
        return;
    }

    if (snapshot_.playing) {
        stop();
    } else {
        (void)playSelectedStation();
    }
    updateMessage();
}

void PlaybackModel::stop()
{
    player_.stop();
    snapshot_.playing = false;
    snapshot_.state = PlaybackState::Stopped;
    updateMessage();
}

void PlaybackModel::setVolume(int volume)
{
    snapshot_.volume = std::clamp(volume, 0, 10);
    if (snapshot_.playing) {
        (void)playSelectedStation();
    }
    updateMessage();
}

void PlaybackModel::setMuted(bool muted)
{
    snapshot_.muted = muted;
    if (snapshot_.playing) {
        (void)playSelectedStation();
    }
    updateMessage();
}

void PlaybackModel::update()
{
    player_.poll();
    if (snapshot_.playing && !player_.running()) {
        snapshot_.playing = false;
        snapshot_.state = PlaybackState::Stopped;
        snapshot_.message = "Stream stopped.";
    }
}

PlaybackSnapshot PlaybackModel::snapshot() const { return snapshot_; }

bool PlaybackModel::playSelectedStation()
{
    if (stations_.empty()) {
        return false;
    }

    const Station& station = stations_[selected_index_];
    std::string error;
    const int effective_volume = snapshot_.muted ? 0 : snapshot_.volume * 10;
    if (!player_.play(station.url, effective_volume, error)) {
        snapshot_.playing = false;
        snapshot_.state = PlaybackState::Error;
        snapshot_.message = error.empty() ? ("Failed to play " + station.name) : error;
        return false;
    }

    snapshot_.playing = true;
    snapshot_.state = PlaybackState::Playing;
    updateMessage();
    return true;
}

void PlaybackModel::updateMessage()
{
    snapshot_.selected_index = selected_index_;
    if (stations_.empty()) {
        snapshot_.message = "No stations loaded.";
        return;
    }

    const Station& station = stations_[selected_index_];
    switch (snapshot_.state) {
        case PlaybackState::Playing:
            snapshot_.message = "Playing " + station.name;
            break;
        case PlaybackState::Paused:
            snapshot_.message = "Paused " + station.name;
            break;
        case PlaybackState::Stopped:
            snapshot_.message = "Stopped at " + station.name;
            break;
        case PlaybackState::Error:
            if (snapshot_.message.empty()) {
                snapshot_.message = "Playback error.";
            }
            break;
    }
}

}  // namespace otr
