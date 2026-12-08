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
        {"Horror Theatre", "http://208.115.212.106:1230/stream", false},
        {"Suspense 24/7", "http://69.162.73.34:8008/stream", false},
        {"Tacoma Noir - detective stories", "https://radio.kopfhome.net/listen/tacoma-noir/radio.mp3", false},
        {"Creepy & Weird OTR", "https://stream.kf7k.com/listen/weird/radio.mp3", false},
        {"Cops & Robbers - police procedurals", "https://stream.kf7k.com/listen/cops/radio.mp3", false},
        {"Old Time Radio KOTR", "https://stream.kf7k.com/listen/otr/radio.mp3", false},
    };
}

}  // namespace otr
