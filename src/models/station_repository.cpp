#include "models/station_repository.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <utility>

namespace otr {
namespace {

constexpr const char* kStoreHeader = "OTRZero stations 2";
constexpr const char* kStoreHeaderV1 = "OTRZero stations 1";
constexpr const char* kRemovedRecordPrefix = "!removed\t";
constexpr const char* kStoreFile = "playlist";

void setError(std::string* error_out, const std::string& message)
{
    if (error_out) {
        *error_out = message;
    }
}

std::string escapeField(const std::string& value)
{
    std::string escaped;
    escaped.reserve(value.size());
    for (char ch : value) {
        switch (ch) {
            case '\\':
                escaped += "\\\\";
                break;
            case '\t':
                escaped += "\\t";
                break;
            case '\n':
                escaped += "\\n";
                break;
            case '\r':
                escaped += "\\r";
                break;
            default:
                escaped.push_back(ch);
                break;
        }
    }
    return escaped;
}

bool unescapeField(const std::string& value, std::string& out)
{
    out.clear();
    out.reserve(value.size());
    for (std::size_t index = 0; index < value.size(); ++index) {
        const char ch = value[index];
        if (ch != '\\') {
            out.push_back(ch);
            continue;
        }
        if (++index >= value.size()) {
            return false;
        }
        switch (value[index]) {
            case '\\':
                out.push_back('\\');
                break;
            case 't':
                out.push_back('\t');
                break;
            case 'n':
                out.push_back('\n');
                break;
            case 'r':
                out.push_back('\r');
                break;
            default:
                return false;
        }
    }
    return true;
}

std::vector<std::string> splitFields(const std::string& line)
{
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t tab = line.find('\t', start);
        if (tab == std::string::npos) {
            fields.push_back(line.substr(start));
            break;
        }
        fields.push_back(line.substr(start, tab - start));
        start = tab + 1;
    }
    return fields;
}

bool parseInt(const std::string& text, int& value)
{
    if (text.empty()) {
        return false;
    }
    try {
        std::size_t consumed = 0;
        const int parsed = std::stoi(text, &consumed, 10);
        if (consumed != text.size()) {
            return false;
        }
        value = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseBool(const std::string& text, bool& value)
{
    if (text == "0") {
        value = false;
        return true;
    }
    if (text == "1") {
        value = true;
        return true;
    }
    return false;
}

bool sourceFromString(const std::string& text, StationSource& source)
{
    int value = 0;
    if (!parseInt(text, value)) {
        return false;
    }
    switch (value) {
        case static_cast<int>(StationSource::Builtin):
        case static_cast<int>(StationSource::Custom):
        case static_cast<int>(StationSource::Search):
        case static_cast<int>(StationSource::Favorite):
            source = static_cast<StationSource>(value);
            return true;
        default:
            return false;
    }
}

std::string stationKeyFromValue(const std::string& id, const std::string& url, const std::string& name)
{
    if (!id.empty()) {
        return "id:" + id;
    }
    if (!url.empty()) {
        return "url:" + url;
    }
    return "name:" + name;
}

}  // namespace

std::string stationKey(const Station& station)
{
    return stationKeyFromValue(station.id, station.url, station.name);
}

StationRepository::StationRepository(std::vector<Station> builtin_stations,
                                     std::filesystem::path storage_path)
    : builtin_stations_(std::move(builtin_stations)),
      storage_path_(std::move(storage_path))
{
}

std::filesystem::path StationRepository::defaultStoragePath()
{
    if (const char* xdg_data_home = std::getenv("XDG_DATA_HOME"); xdg_data_home && *xdg_data_home) {
        return std::filesystem::path(xdg_data_home) / "otrzero" / kStoreFile;
    }
    if (const char* home = std::getenv("HOME"); home && *home) {
        return std::filesystem::path(home) / ".local" / "share" / "otrzero" / kStoreFile;
    }
    return std::filesystem::path("/tmp") / "otrzero" / kStoreFile;
}

bool StationRepository::load(std::string* error_out)
{
    if (error_out) {
        error_out->clear();
    }

    user_stations_.clear();
    removed_builtin_keys_.clear();

    std::error_code ec;
    if (!std::filesystem::exists(storage_path_, ec)) {
        if (ec) {
            setError(error_out, "could not inspect station store: " + ec.message());
            return false;
        }
        return true;
    }

    std::ifstream in(storage_path_, std::ios::binary);
    if (!in.is_open()) {
        setError(error_out, "could not open station store");
        return false;
    }

    std::string header;
    if (!std::getline(in, header)) {
        setError(error_out, "station store is empty or unreadable");
        return false;
    }
    if (!header.empty() && header.back() == '\r') {
        header.pop_back();
    }
    const bool is_v1 = header == kStoreHeaderV1;
    if (header != kStoreHeader && !is_v1) {
        setError(error_out, "unsupported station store header");
        return false;
    }

    std::vector<Station> loaded;
    std::vector<std::string> removed_keys;
    std::string line;
    std::size_t line_number = 1;
    while (std::getline(in, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }

        if (!is_v1 && line.rfind(kRemovedRecordPrefix, 0) == 0) {
            std::string removed_key;
            if (!unescapeField(line.substr(std::char_traits<char>::length(kRemovedRecordPrefix)), removed_key) ||
                removed_key.empty()) {
                setError(error_out, "invalid removed station record at line " + std::to_string(line_number));
                return false;
            }
            if (std::find(removed_keys.begin(), removed_keys.end(), removed_key) == removed_keys.end()) {
                removed_keys.push_back(std::move(removed_key));
            }
            continue;
        }

        const std::vector<std::string> raw_fields = splitFields(line);
        if (raw_fields.size() != 10) {
            setError(error_out, "malformed station record at line " + std::to_string(line_number));
            return false;
        }

        std::vector<std::string> fields(raw_fields.size());
        for (std::size_t index = 0; index < raw_fields.size(); ++index) {
            if (!unescapeField(raw_fields[index], fields[index])) {
                setError(error_out, "invalid escape in station record at line " + std::to_string(line_number));
                return false;
            }
        }

        Station station;
        station.id = std::move(fields[0]);
        station.name = std::move(fields[1]);
        station.url = std::move(fields[2]);
        station.codec = std::move(fields[3]);
        if (!parseInt(fields[4], station.bitrate) || station.bitrate < 0) {
            setError(error_out, "invalid bitrate at line " + std::to_string(line_number));
            return false;
        }
        station.countrycode = std::move(fields[5]);
        station.tags = std::move(fields[6]);
        if (!sourceFromString(fields[7], station.source)) {
            setError(error_out, "invalid station source at line " + std::to_string(line_number));
            return false;
        }
        if (!parseBool(fields[8], station.is_default) || !parseBool(fields[9], station.is_favorite)) {
            setError(error_out, "invalid station flag at line " + std::to_string(line_number));
            return false;
        }

        loaded.push_back(std::move(station));
    }

    if (in.bad()) {
        setError(error_out, "error reading station store");
        return false;
    }

    user_stations_ = std::move(loaded);
    removed_builtin_keys_ = std::move(removed_keys);
    return true;
}

bool StationRepository::save(std::string* error_out) const
{
    if (error_out) {
        error_out->clear();
    }

    const std::filesystem::path parent = storage_path_.parent_path();
    std::error_code ec;
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            setError(error_out, "could not create station store directory: " + ec.message());
            return false;
        }
    }

    std::filesystem::path temp_path = storage_path_;
    temp_path += ".tmp";

    bool write_failed = false;
    {
        std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            setError(error_out, "could not open temporary station store for writing");
            return false;
        }

        out << kStoreHeader << '\n';
        for (const Station& station : user_stations_) {
            out << escapeField(station.id) << '\t'
                << escapeField(station.name) << '\t'
                << escapeField(station.url) << '\t'
                << escapeField(station.codec) << '\t'
                << station.bitrate << '\t'
                << escapeField(station.countrycode) << '\t'
                << escapeField(station.tags) << '\t'
                << static_cast<int>(station.source) << '\t'
                << (station.is_default ? 1 : 0) << '\t'
                << (station.is_favorite ? 1 : 0) << '\n';
        }
        for (const std::string& removed_key : removed_builtin_keys_) {
            out << kRemovedRecordPrefix << escapeField(removed_key) << '\n';
        }

        out.flush();
        write_failed = !out.good();
    }

    if (write_failed) {
        std::error_code remove_ec;
        std::filesystem::remove(temp_path, remove_ec);
        setError(error_out, "failed while writing station store");
        return false;
    }

    std::filesystem::rename(temp_path, storage_path_, ec);
    if (ec) {
        std::error_code remove_ec;
        std::filesystem::remove(temp_path, remove_ec);
        setError(error_out, "could not replace station store: " + ec.message());
        return false;
    }

    return true;
}

std::vector<Station> StationRepository::stations() const
{
    std::vector<Station> merged;
    merged.reserve(builtin_stations_.size() + user_stations_.size());
    for (const Station& builtin : builtin_stations_) {
        if (!isBuiltinRemoved(stationKey(builtin))) {
            merged.push_back(builtin);
        }
    }

    for (const Station& user_station : user_stations_) {
        const std::string key = stationKey(user_station);
        if (isBuiltinRemoved(key)) {
            continue;
        }
        bool applied_to_builtin = false;
        for (Station& merged_station : merged) {
            if (stationKey(merged_station) == key) {
                merged_station.is_favorite = user_station.is_favorite;
                applied_to_builtin = true;
                break;
            }
        }
        if (!applied_to_builtin) {
            merged.push_back(user_station);
        }
    }
    return merged;
}

std::vector<Station> StationRepository::favorites() const
{
    std::vector<Station> result;
    for (const Station& station : stations()) {
        if (station.is_favorite) {
            result.push_back(station);
        }
    }
    return result;
}

bool StationRepository::isFavorite(const Station& station) const
{
    const std::string key = stationKey(station);
    for (const Station& merged_station : stations()) {
        if (stationKey(merged_station) == key) {
            return merged_station.is_favorite;
        }
    }
    return false;
}

bool StationRepository::matchesBuiltin(const std::string& key) const
{
    for (const Station& builtin : builtin_stations_) {
        if (stationKey(builtin) == key) {
            return true;
        }
    }
    return false;
}

bool StationRepository::isBuiltinRemoved(const std::string& key) const
{
    return std::find(removed_builtin_keys_.begin(), removed_builtin_keys_.end(), key) != removed_builtin_keys_.end();
}

bool StationRepository::eraseRemovedBuiltin(const std::string& key)
{
    const auto it = std::find(removed_builtin_keys_.begin(), removed_builtin_keys_.end(), key);
    if (it == removed_builtin_keys_.end()) {
        return false;
    }
    removed_builtin_keys_.erase(it);
    return true;
}

bool StationRepository::addStation(Station station, std::string* error_out)
{
    const std::string key = stationKey(station);
    const bool unhidden_builtin = eraseRemovedBuiltin(key);
    auto existing = std::find_if(user_stations_.begin(), user_stations_.end(),
                                 [&key](const Station& item) { return stationKey(item) == key; });

    if (existing != user_stations_.end()) {
        station.is_favorite = station.is_favorite || existing->is_favorite;
        *existing = std::move(station);
        return save(error_out);
    }
    if (matchesBuiltin(key)) {
        if (!station.is_favorite) {
            // The built-in copy is already present in the merged station list.
            return unhidden_builtin ? save(error_out) : true;
        }
        user_stations_.push_back(std::move(station));
        return save(error_out);
    }

    user_stations_.push_back(std::move(station));
    return save(error_out);
}

bool StationRepository::removeStation(const std::string& key, std::string* error_out)
{
    bool changed = false;
    const auto previous_size = user_stations_.size();
    user_stations_.erase(
        std::remove_if(user_stations_.begin(), user_stations_.end(),
                       [&key](const Station& item) { return stationKey(item) == key; }),
        user_stations_.end());
    if (user_stations_.size() != previous_size) {
        changed = true;
    }

    if (matchesBuiltin(key) && !isBuiltinRemoved(key)) {
        removed_builtin_keys_.push_back(key);
        changed = true;
    }

    if (!changed) {
        return true;
    }
    return save(error_out);
}

bool StationRepository::toggleFavorite(const Station& station, std::string* error_out)
{
    const std::string key = stationKey(station);
    const bool currently_favorite = isFavorite(station);
    if (!currently_favorite) {
        eraseRemovedBuiltin(key);
    }

    auto existing = std::find_if(user_stations_.begin(), user_stations_.end(),
                                 [&key](const Station& item) { return stationKey(item) == key; });

    if (currently_favorite) {
        if (existing != user_stations_.end()) {
            if (matchesBuiltin(key) || existing->source == StationSource::Favorite) {
                user_stations_.erase(existing);
            } else {
                existing->is_favorite = false;
            }
        }
    } else {
        if (existing != user_stations_.end()) {
            existing->is_favorite = true;
        } else {
            Station record = station;
            record.is_favorite = true;
            record.source = matchesBuiltin(key) ? StationSource::Builtin : StationSource::Favorite;
            user_stations_.push_back(std::move(record));
        }
    }

    return save(error_out);
}

}  // namespace otr
