#pragma once

#include "models/station.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace otr {

// Stable identity key used to merge/persist stations. Prefers the remote
// station UUID when present, otherwise falls back to the stream URL.
std::string stationKey(const Station& station);

class StationRepository {
public:
    explicit StationRepository(std::vector<Station> builtin_stations = {},
                               std::filesystem::path storage_path = defaultStoragePath());

    static std::filesystem::path defaultStoragePath();

    // Load the persisted user station/favorite records. Missing files are
    // treated as an empty store.
    bool load(std::string* error_out = nullptr);

    // Write user station/favorite records atomically via a .tmp file.
    bool save(std::string* error_out = nullptr) const;

    // Built-in stations merged with persistent user entries. Favorite state
    // for built-in stations is applied without duplicating the built-in.
    std::vector<Station> stations() const;
    std::vector<Station> favorites() const;

    const std::vector<Station>& userStations() const noexcept { return user_stations_; }
    const std::filesystem::path& storagePath() const noexcept { return storage_path_; }

    bool isFavorite(const Station& station) const;

    // Add or update a user station. Existing favorite state is preserved
    // unless the incoming station explicitly marks itself as a favorite.
    bool addStation(Station station, std::string* error_out = nullptr);

    // Remove a user station or persistently delete a built-in station by key.
    bool removeStation(const std::string& key, std::string* error_out = nullptr);

    // Toggle favorite state for a built-in or user station.
    bool toggleFavorite(const Station& station, std::string* error_out = nullptr);

private:
    std::vector<Station> builtin_stations_;
    std::vector<Station> user_stations_;
    std::vector<std::string> removed_builtin_keys_;
    std::filesystem::path storage_path_;

    bool matchesBuiltin(const std::string& key) const;
    bool isBuiltinRemoved(const std::string& key) const;
    bool eraseRemovedBuiltin(const std::string& key);
};

}  // namespace otr
