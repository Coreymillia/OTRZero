#pragma once

#include <string>
#include <utility>

namespace otr {

enum class StationSource {
    Builtin,
    Custom,
    Search,
    Favorite,
};

struct Station {
    Station() = default;

    Station(std::string station_name, std::string station_url, bool default_station = false)
        : name(std::move(station_name)),
          url(std::move(station_url)),
          is_default(default_station)
    {
    }

    // Existing fields kept in their original order for compatibility.
    std::string name;
    std::string url;
    bool is_default = false;

    // Stable identity, such as a Radio Browser stationuuid for remote stations.
    std::string id;
    std::string codec;
    int bitrate = 0;
    std::string countrycode;
    std::string tags;
    StationSource source = StationSource::Builtin;
    bool is_favorite = false;
};

}  // namespace otr
