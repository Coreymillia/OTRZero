#include "core/battery_monitor.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <vector>

namespace otr {
namespace {

std::string trim(std::string value)
{
    auto is_space = [](unsigned char ch) { return std::isspace(ch) != 0; };

    value.erase(value.begin(), std::find_if(value.begin(), value.end(), [&](char ch) {
                    return !is_space(static_cast<unsigned char>(ch));
                }));
    value.erase(std::find_if(value.rbegin(), value.rend(), [&](char ch) {
                    return !is_space(static_cast<unsigned char>(ch));
                }).base(),
                value.end());
    return value;
}

bool pathExists(const std::filesystem::path& path)
{
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

}  // namespace

std::optional<std::string> BatteryMonitor::readTextFile(const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file) {
        return std::nullopt;
    }

    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    content = trim(content);
    if (content.empty()) {
        return std::nullopt;
    }
    return content;
}

std::optional<int> BatteryMonitor::readIntFile(const std::filesystem::path& path)
{
    const auto text = readTextFile(path);
    if (!text) {
        return std::nullopt;
    }

    try {
        return std::stoi(*text);
    } catch (...) {
        return std::nullopt;
    }
}

std::filesystem::path BatteryMonitor::findBatteryRoot()
{
    static const std::vector<std::filesystem::path> candidates{
        "/sys/class/power_supply/BAT0",
        "/sys/class/power_supply/BAT1",
        "/sys/class/power_supply/battery",
    };

    for (const auto& candidate : candidates) {
        if (pathExists(candidate / "capacity") || pathExists(candidate / "status")) {
            return candidate;
        }
    }
    return {};
}

bool BatteryMonitor::readOnlineState(const std::filesystem::path& path)
{
    const auto value = readIntFile(path);
    return value && *value != 0;
}

BatterySnapshot BatteryMonitor::readBattery(const std::filesystem::path& root)
{
    BatterySnapshot snapshot;
    if (root.empty()) {
        return snapshot;
    }

    snapshot.available = true;

    const auto capacity = readIntFile(root / "capacity");
    if (capacity) {
        snapshot.percent = std::clamp(*capacity, 0, 100);
    }

    const auto status = readTextFile(root / "status");
    if (status) {
        const std::string lower = [&]() {
            std::string value = *status;
            for (char& ch : value) {
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            }
            return value;
        }();
        snapshot.charging = (lower == "charging");
        snapshot.ac_connected = snapshot.charging || lower == "full";
    }

    return snapshot;
}

BatterySnapshot BatteryMonitor::poll() const
{
    BatterySnapshot snapshot;
    const auto root = findBatteryRoot();
    if (!root.empty()) {
        snapshot = readBattery(root);
    }

    static const std::vector<std::filesystem::path> ac_candidates{
        "/sys/class/power_supply/AC/online",
        "/sys/class/power_supply/ACAD/online",
        "/sys/class/power_supply/ADP0/online",
        "/sys/class/power_supply/USB/online",
        "/sys/class/power_supply/usb/online",
    };

    for (const auto& candidate : ac_candidates) {
        if (readOnlineState(candidate)) {
            snapshot.ac_connected = true;
            snapshot.available = true;
            break;
        }
    }

    if (!snapshot.available && snapshot.percent >= 0) {
        snapshot.available = true;
    }

    return snapshot;
}

}  // namespace otr
