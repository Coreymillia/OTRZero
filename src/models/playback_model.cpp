#include "models/playback_model.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace otr {
namespace {

constexpr int kVolumeStep = 5;
constexpr auto kVolumeFeedbackDuration = std::chrono::seconds(2);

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

PlaybackModel::PlaybackModel(std::vector<Station> stations, std::filesystem::path storage_path)
    : repository_(std::move(stations), std::move(storage_path))
{
    (void)repository_.load();
    stations_ = repository_.stations();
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

const std::string& PlaybackModel::customStreamUrl() const noexcept { return custom_stream_url_; }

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
    snapshot_.volume = std::clamp(volume, 0, 100);
    snapshot_.volume_feedback_visible = true;
    volume_feedback_until_ = std::chrono::steady_clock::now() + kVolumeFeedbackDuration;
    if (snapshot_.playing) {
        (void)playSelectedStation();
    }
    updateMessage();
}

void PlaybackModel::setMuted(bool muted)
{
    snapshot_.muted = muted;
    snapshot_.volume_feedback_visible = true;
    volume_feedback_until_ = std::chrono::steady_clock::now() + kVolumeFeedbackDuration;
    if (snapshot_.playing) {
        (void)playSelectedStation();
    }
    updateMessage();
}

void PlaybackModel::addCustomStation(std::string url)
{
    if (url.empty()) {
        return;
    }

    const bool was_playing = snapshot_.playing;
    custom_stream_url_ = url;

    std::size_t custom_count = 0;
    for (const Station& existing : stations_) {
        if (existing.source == StationSource::Custom) {
            ++custom_count;
        }
    }

    Station station;
    station.name = "Custom " + std::to_string(custom_count + 1);
    station.url = std::move(url);
    station.source = StationSource::Custom;
    const std::string key = stationKey(station);

    (void)repository_.addStation(std::move(station));
    reloadStations(false);

    const std::size_t added_index = findStationIndex(key);
    if (added_index < stations_.size()) {
        selected_index_ = added_index;
    } else if (!stations_.empty()) {
        selected_index_ = stations_.size() - 1;
    }
    snapshot_.selected_index = selected_index_;

    if (was_playing && !stations_.empty()) {
        (void)playSelectedStation();
    } else {
        updateMessage();
    }
}

bool PlaybackModel::addStation(Station station)
{
    const bool was_playing = snapshot_.playing;
    const std::string key = stationKey(station);
    const bool saved = repository_.addStation(std::move(station));
    reloadStations(false);

    const std::size_t added_index = findStationIndex(key);
    if (added_index < stations_.size()) {
        selected_index_ = added_index;
    } else if (!stations_.empty()) {
        selected_index_ = stations_.size() - 1;
    }
    snapshot_.selected_index = selected_index_;

    if (was_playing && !stations_.empty()) {
        (void)playSelectedStation();
    } else {
        updateMessage();
    }
    return saved;
}

bool PlaybackModel::removeStation(const std::string& key)
{
    const std::string selected_key =
        (!stations_.empty() && selected_index_ < stations_.size()) ? stationKey(stations_[selected_index_]) : std::string();
    const bool saved = repository_.removeStation(key);
    reloadStations(true);

    const bool selected_still_exists = !selected_key.empty() && findStationIndex(selected_key) < stations_.size();
    if (!selected_key.empty() && !selected_still_exists && snapshot_.playing) {
        stop();
    } else {
        updateMessage();
    }
    return saved;
}

bool PlaybackModel::toggleFavorite(const Station& station)
{
    const bool saved = repository_.toggleFavorite(station);
    reloadStations(true);
    updateMessage();
    return saved;
}

bool PlaybackModel::isFavorite(const Station& station) const
{
    return repository_.isFavorite(station);
}

std::vector<Station> PlaybackModel::favorites() const
{
    return repository_.favorites();
}

void PlaybackModel::update()
{
    player_.poll();
    if (snapshot_.volume_feedback_visible && std::chrono::steady_clock::now() >= volume_feedback_until_) {
        snapshot_.volume_feedback_visible = false;
    }
    if (snapshot_.playing && !player_.running()) {
        snapshot_.playing = false;
        snapshot_.state = PlaybackState::Stopped;
        snapshot_.message = "Stream stopped.";
    }
}

PlaybackSnapshot PlaybackModel::snapshot() const { return snapshot_; }

void PlaybackModel::reloadStations(bool preserve_selection)
{
    const std::string selected_key =
        (preserve_selection && !stations_.empty() && selected_index_ < stations_.size())
            ? stationKey(stations_[selected_index_])
            : std::string();

    stations_ = repository_.stations();

    if (stations_.empty()) {
        selected_index_ = 0;
        snapshot_.selected_index = 0;
        return;
    }

    std::size_t next_index = selected_index_;
    if (!selected_key.empty()) {
        const std::size_t matched_index = findStationIndex(selected_key);
        if (matched_index < stations_.size()) {
            next_index = matched_index;
        }
    }
    if (next_index >= stations_.size()) {
        next_index = stations_.size() - 1;
    }

    selected_index_ = next_index;
    snapshot_.selected_index = selected_index_;
}

std::size_t PlaybackModel::findStationIndex(const std::string& key) const
{
    for (std::size_t index = 0; index < stations_.size(); ++index) {
        if (stationKey(stations_[index]) == key) {
            return index;
        }
    }
    return stations_.size();
}

bool PlaybackModel::playSelectedStation()
{
    if (stations_.empty()) {
        return false;
    }

    const Station& station = stations_[selected_index_];
    std::string error;
    const int effective_volume = snapshot_.muted ? 0 : snapshot_.volume;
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

    switch (snapshot_.state) {
        case PlaybackState::Playing:
            snapshot_.message = "Playing";
            break;
        case PlaybackState::Paused:
            snapshot_.message = "Paused";
            break;
        case PlaybackState::Stopped:
            snapshot_.message = "Stopped";
            break;
        case PlaybackState::Error:
            if (snapshot_.message.empty()) {
                snapshot_.message = "Playback error.";
            }
            break;
    }
}

std::int32_t PlaybackModel::volumeStep() const noexcept
{
    return kVolumeStep;
}

}  // namespace otr
