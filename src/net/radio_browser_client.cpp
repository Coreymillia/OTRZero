#include "net/radio_browser_client.hpp"

#include <nlohmann/json.hpp>

#include <curl/curl.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <mutex>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace otr {
namespace {

using Json = nlohmann::json;

constexpr const char* kUserAgent = "OTRZero/1.1.2";
constexpr const char* kSearchPath = "/json/stations/search?hidebroken=true";
constexpr const char* kOtrPresetTag = "old time radio";
constexpr long kConnectTimeoutMs = 5000L;
constexpr long kRequestTimeoutMs = 12000L;
constexpr std::size_t kMaxResponseBytes = 2 * 1024 * 1024;

struct CurlGlobalState {
    CurlGlobalState() { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlGlobalState() { curl_global_cleanup(); }
};

void ensureCurlInitialized()
{
    static CurlGlobalState state;
    (void)state;
}

struct CurlHandle {
    CURL* handle = curl_easy_init();
    ~CurlHandle()
    {
        if (handle) {
            curl_easy_cleanup(handle);
        }
    }
};

std::string trim(std::string_view value)
{
    std::size_t start = 0;
    while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start])) != 0) {
        ++start;
    }
    std::size_t end = value.size();
    while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
        --end;
    }
    return std::string(value.substr(start, end - start));
}

bool startsWithHttpScheme(const std::string& url)
{
    return url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0;
}

std::string urlEncode(std::string_view value)
{
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size());
    for (const unsigned char ch : value) {
        const bool unreserved =
            (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' || ch == '~';
        if (unreserved) {
            out.push_back(static_cast<char>(ch));
        } else {
            out.push_back('%');
            out.push_back(kHex[(ch >> 4) & 0x0F]);
            out.push_back(kHex[ch & 0x0F]);
        }
    }
    return out;
}

void appendQueryParameter(std::string& url, const char* name, const std::string& value)
{
    const std::string trimmed = trim(value);
    if (trimmed.empty()) {
        return;
    }
    url.push_back('&');
    url += name;
    url.push_back('=');
    url += urlEncode(trimmed);
}

std::string buildSearchUrl(const std::string& mirror, const StationSearchQuery& query)
{
    std::string url = mirror + kSearchPath;
    url += "&order=clickcount&reverse=true";

    const int clamped_limit = std::clamp(query.limit, 1, 250);
    url += "&limit=" + std::to_string(clamped_limit);

    appendQueryParameter(url, "name", query.name);
    appendQueryParameter(url, "countrycode", query.countrycode);
    appendQueryParameter(url, "language", query.language);
    appendQueryParameter(url, "tag", query.tag);
    return url;
}

struct ResponseBuffer {
    std::string body;
    bool too_large = false;
};

std::size_t writeCallback(char* pointer, std::size_t size, std::size_t count, void* user_data)
{
    auto* buffer = static_cast<ResponseBuffer*>(user_data);
    if (!buffer) {
        return 0;
    }
    const std::size_t total = size * count;
    if (total > kMaxResponseBytes || buffer->body.size() > kMaxResponseBytes - total) {
        buffer->too_large = true;
        return 0;
    }
    buffer->body.append(pointer, total);
    return total;
}

int progressCallback(void* user_data, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
    const auto* cancel = static_cast<const std::atomic<bool>*>(user_data);
    return (cancel && cancel->load(std::memory_order_relaxed)) ? 1 : 0;
}

std::string stringField(const Json& object, const char* key)
{
    if (!object.is_object()) {
        return {};
    }
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) {
        return {};
    }
    return it->get<std::string>();
}

int intField(const Json& object, const char* key)
{
    if (!object.is_object()) {
        return 0;
    }
    const auto it = object.find(key);
    if (it == object.end()) {
        return 0;
    }
    if (it->is_number_integer()) {
        return std::max(0, it->get<int>());
    }
    if (it->is_number_unsigned()) {
        const auto value = it->get<unsigned long long>();
        return value > 1000000ULL ? 0 : static_cast<int>(value);
    }
    if (it->is_number_float()) {
        return std::max(0, static_cast<int>(it->get<double>()));
    }
    return 0;
}

bool parseStations(const std::string& body,
                   const std::atomic<bool>* cancel_requested,
                   std::vector<Station>& stations_out,
                   std::string& error_out)
{
    stations_out.clear();
    error_out.clear();

    Json document = Json::parse(body, nullptr, false);
    if (document.is_discarded()) {
        error_out = "Radio Browser returned invalid data.";
        return false;
    }
    if (!document.is_array()) {
        error_out = "Radio Browser response was not a station list.";
        return false;
    }

    std::unordered_set<std::string> seen;
    stations_out.reserve(document.size());

    for (const Json& item : document) {
        if (cancel_requested && cancel_requested->load(std::memory_order_relaxed)) {
            return false;
        }
        if (!item.is_object()) {
            continue;
        }

        const std::string id = trim(stringField(item, "stationuuid"));
        const std::string name = trim(stringField(item, "name"));
        std::string url = trim(stringField(item, "url_resolved"));
        if (url.empty()) {
            url = trim(stringField(item, "url"));
        }
        if (name.empty() || !startsWithHttpScheme(url)) {
            continue;
        }

        const std::string key = id.empty() ? url : id;
        if (!seen.insert(key).second) {
            continue;
        }

        Station station;
        station.id = id;
        station.name = name;
        station.url = std::move(url);
        station.codec = trim(stringField(item, "codec"));
        station.bitrate = intField(item, "bitrate");
        station.countrycode = trim(stringField(item, "countrycode"));
        station.tags = trim(stringField(item, "tags"));
        station.source = StationSource::Search;
        station.is_favorite = false;
        stations_out.push_back(std::move(station));
    }

    return true;
}

enum class FetchFailure {
    None,
    Cancelled,
    Timeout,
    Network,
    InvalidResponse,
};

FetchFailure fetchUrl(const std::string& url,
                      const std::atomic<bool>* cancel_requested,
                      std::string& body_out,
                      std::string& error_out)
{
    ensureCurlInitialized();

    CurlHandle curl;
    if (!curl.handle) {
        error_out = "Could not initialize HTTP client.";
        return FetchFailure::Network;
    }

    ResponseBuffer buffer;
    curl_easy_setopt(curl.handle, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl.handle, CURLOPT_USERAGENT, kUserAgent);
    curl_easy_setopt(curl.handle, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl.handle, CURLOPT_MAXREDIRS, 3L);
    curl_easy_setopt(curl.handle, CURLOPT_CONNECTTIMEOUT_MS, kConnectTimeoutMs);
    curl_easy_setopt(curl.handle, CURLOPT_TIMEOUT_MS, kRequestTimeoutMs);
    curl_easy_setopt(curl.handle, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl.handle, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl.handle, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl.handle, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl.handle, CURLOPT_WRITEDATA, &buffer);
    curl_easy_setopt(curl.handle, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl.handle, CURLOPT_XFERINFOFUNCTION, progressCallback);
    curl_easy_setopt(curl.handle, CURLOPT_XFERINFODATA, cancel_requested);

    const CURLcode result = curl_easy_perform(curl.handle);

    if (cancel_requested && cancel_requested->load(std::memory_order_relaxed)) {
        return FetchFailure::Cancelled;
    }
    if (buffer.too_large) {
        error_out = "Radio Browser response was too large.";
        return FetchFailure::InvalidResponse;
    }
    if (result == CURLE_OPERATION_TIMEDOUT) {
        error_out = "Search timed out.";
        return FetchFailure::Timeout;
    }
    if (result != CURLE_OK) {
        error_out = curl_easy_strerror(result);
        return FetchFailure::Network;
    }

    body_out = std::move(buffer.body);
    return FetchFailure::None;
}

}  // namespace

StationSearchQuery otrPresetSearchQuery(std::string name)
{
    StationSearchQuery query;
    query.name = std::move(name);
    query.tag = kOtrPresetTag;
    query.limit = 50;
    return query;
}

RadioBrowserClient::RadioBrowserClient() = default;

RadioBrowserClient::~RadioBrowserClient()
{
    cancel();
    joinWorker();
}

void RadioBrowserClient::joinWorker()
{
    if (worker_.joinable()) {
        worker_.join();
    }
}

void RadioBrowserClient::startSearch(StationSearchQuery query)
{
    cancel();
    joinWorker();

    {
        std::lock_guard<std::mutex> lock(result_mutex_);
        completed_result_.reset();
    }

    cancel_requested_.store(false, std::memory_order_relaxed);
    in_progress_.store(true, std::memory_order_relaxed);

    worker_ = std::thread([this, query = std::move(query)]() mutable {
        StationSearchResult result = searchOnce(query, &cancel_requested_);
        {
            std::lock_guard<std::mutex> lock(result_mutex_);
            completed_result_ = std::move(result);
        }
        in_progress_.store(false, std::memory_order_relaxed);
    });
}

std::optional<StationSearchResult> RadioBrowserClient::takeResult()
{
    std::optional<StationSearchResult> result;
    {
        std::lock_guard<std::mutex> lock(result_mutex_);
        if (completed_result_) {
            result = std::move(*completed_result_);
            completed_result_.reset();
        }
    }
    if (result) {
        joinWorker();
    }
    return result;
}

bool RadioBrowserClient::searchInProgress() const noexcept
{
    return in_progress_.load(std::memory_order_relaxed);
}

void RadioBrowserClient::cancel()
{
    cancel_requested_.store(true, std::memory_order_relaxed);
}

StationSearchResult RadioBrowserClient::searchOnce(const StationSearchQuery& query,
                                                   std::atomic<bool>* cancel_requested)
{
    StationSearchResult result;
    ensureCurlInitialized();

    if (cancel_requested && cancel_requested->load(std::memory_order_relaxed)) {
        result.cancelled = true;
        result.error = "Search cancelled.";
        return result;
    }

    static constexpr std::array<const char*, 3> kMirrors = {
        "https://de1.api.radio-browser.info",
        "https://de2.api.radio-browser.info",
        "https://all.api.radio-browser.info",
    };

    static std::atomic<unsigned int> next_mirror{0};
    const std::size_t start_index =
        next_mirror.fetch_add(1, std::memory_order_relaxed) % kMirrors.size();

    std::string last_error;
    bool saw_timeout = false;
    bool saw_invalid_response = false;

    for (std::size_t attempt = 0; attempt < kMirrors.size(); ++attempt) {
        if (cancel_requested && cancel_requested->load(std::memory_order_relaxed)) {
            result.cancelled = true;
            result.error = "Search cancelled.";
            return result;
        }

        const std::string base_url = kMirrors[(start_index + attempt) % kMirrors.size()];
        const std::string request_url = buildSearchUrl(base_url, query);

        std::string body;
        std::string fetch_error;
        const FetchFailure failure = fetchUrl(request_url, cancel_requested, body, fetch_error);
        if (failure == FetchFailure::Cancelled) {
            result.cancelled = true;
            result.error = "Search cancelled.";
            return result;
        }
        if (failure == FetchFailure::Timeout) {
            saw_timeout = true;
            last_error = fetch_error;
            continue;
        }
        if (failure != FetchFailure::None) {
            last_error = fetch_error;
            continue;
        }

        std::vector<Station> stations;
        std::string parse_error;
        if (!parseStations(body, cancel_requested, stations, parse_error)) {
            if (cancel_requested && cancel_requested->load(std::memory_order_relaxed)) {
                result.cancelled = true;
                result.error = "Search cancelled.";
                return result;
            }
            saw_invalid_response = true;
            last_error = parse_error;
            continue;
        }

        result.success = true;
        result.stations = std::move(stations);
        return result;
    }

    if (saw_timeout) {
        result.error = "Search timed out. Try a narrower search.";
    } else if (saw_invalid_response) {
        result.error = last_error.empty() ? "Radio Browser returned invalid data." : last_error;
    } else {
        result.error = "Radio Browser unavailable. Try again.";
    }
    return result;
}

}  // namespace otr
