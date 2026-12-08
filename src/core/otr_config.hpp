#pragma once

#include <string>

namespace otr {

struct OtrConfig {
    std::string app_name = "OTRZero";
    int screen_width = 320;
    int screen_height = 170;
    std::string storage_dir = "";
};

OtrConfig defaultOtrConfig();

}  // namespace otr
