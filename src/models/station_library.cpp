#include "models/station_library.hpp"

#include <vector>

namespace otr {

std::vector<Station> defaultStations()
{
    return {
        {"1940s Radio", "http://149.255.60.195:8256/stream", true},
        {"American Comedy", "http://149.255.60.193:8162/stream", false},
        {"American Classics", "http://149.255.60.194:8043/stream", false},
        {"Jazz Central", "http://149.255.60.195:8027/stream", false},
        {"Comedy Gold", "http://149.255.60.195:8150/stream", false},
        {"Mystery Radio", "http://149.255.60.195:8168/stream", false},
        {"Crime & Suspense", "http://149.255.60.193:8168/stream", false},
        {"Crime Radio", "http://149.255.60.194:8039/stream", false},
        {"Adventure Stories", "http://149.255.60.195:8162/stream", false},
        {"Drama Radio", "http://149.255.60.195:8174/stream", false},
        {"Nostalgia Lane", "http://149.255.60.195:8180/stream", false},
        {"Science Fiction", "http://149.255.60.194:8110/stream", false},
    };
}

}  // namespace otr
