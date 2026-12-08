#pragma once

#include "core/otr_config.hpp"
#include "device/otr_graphics_hal.hpp"
#include "device/otr_device_screen.hpp"
#include "models/playback_model.hpp"
#include "ui/otr_ui_shell.hpp"

#include <vector>

namespace otr {

class OtrDeviceApp {
public:
    explicit OtrDeviceApp(OtrConfig config, std::vector<Station> stations);

    int run();

private:
    OtrConfig config_;
    std::vector<Station> stations_;
    PlaybackModel playback_;
    OtrGraphicsHal graphics_;
    OtrDeviceScreen screen_;
    OtrUiShell controller_;
    bool quit_requested_ = false;

    void onKey(std::uint32_t key, bool pressed);
};

}  // namespace otr
