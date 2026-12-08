#pragma once

#include <string>

namespace otr {

struct Station {
    std::string name;
    std::string url;
    bool is_default = false;
};

}  // namespace otr
