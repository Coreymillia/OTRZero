#pragma once

namespace otr {

struct BatterySnapshot {
    bool available = false;
    bool charging = false;
    bool ac_connected = false;
    int percent = -1;
};

}  // namespace otr
