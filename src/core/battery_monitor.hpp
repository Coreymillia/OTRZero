#pragma once

#include "models/battery_model.hpp"

#include <filesystem>
#include <optional>
#include <string>

namespace otr {

class BatteryMonitor {
public:
    BatterySnapshot poll() const;

private:
    static std::optional<std::string> readTextFile(const std::filesystem::path& path);
    static std::optional<int> readIntFile(const std::filesystem::path& path);
    static std::filesystem::path findBatteryRoot();
    static BatterySnapshot readBattery(const std::filesystem::path& root);
    static bool readOnlineState(const std::filesystem::path& path);
};

}  // namespace otr
