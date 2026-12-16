#pragma once

#include "models/station.hpp"

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace otr {

struct StationSearchQuery {
    std::string name;
    std::string countrycode;
    std::string language;
    std::string tag;
    int limit = 50;
};

// Convenience preset for OTR-focused searches.
StationSearchQuery otrPresetSearchQuery(std::string name = {});

struct StationSearchResult {
    bool success = false;
    bool cancelled = false;
    std::vector<Station> stations;
    std::string error;
};

class RadioBrowserClient {
public:
    RadioBrowserClient();
    ~RadioBrowserClient();

    RadioBrowserClient(const RadioBrowserClient&) = delete;
    RadioBrowserClient& operator=(const RadioBrowserClient&) = delete;

    // Starts an asynchronous search, replacing any in-flight search. Results
    // are retrieved from the main loop with takeResult().
    void startSearch(StationSearchQuery query);

    // Returns a completed result once, if one is ready.
    std::optional<StationSearchResult> takeResult();

    bool searchInProgress() const noexcept;
    void cancel();

    // Blocking search, safe to call from a worker thread.
    static StationSearchResult searchOnce(const StationSearchQuery& query,
                                          std::atomic<bool>* cancel_requested = nullptr);

private:
    std::atomic<bool> cancel_requested_{false};
    std::atomic<bool> in_progress_{false};
    mutable std::mutex result_mutex_;
    std::optional<StationSearchResult> completed_result_;
    std::thread worker_;

    void joinWorker();
};

}  // namespace otr
