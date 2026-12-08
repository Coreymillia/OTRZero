#pragma once

#include "core/otr_config.hpp"
#include "models/playback_model.hpp"
#include "ui/otr_ui_shell.hpp"

#include <vector>

#if OTR_USE_LVGL
#include "device/otr_device_app.hpp"
#endif

namespace otr {

class OtrApp {
public:
    explicit OtrApp(OtrConfig config = defaultOtrConfig());

    int run();

private:
    OtrConfig config_;
    std::vector<Station> stations_;
    PlaybackModel playback_;
    OtrUiShell ui_;

    void printBanner() const;
    void printStations() const;
    void printControls() const;
};

}  // namespace otr
