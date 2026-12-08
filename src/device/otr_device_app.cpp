#include "device/otr_device_app.hpp"

#include "ui/device_keys.hpp"

#if OTR_USE_LVGL
#include <lvgl.h>
#endif

#include <chrono>
#include <thread>
#include <utility>

namespace otr {

OtrDeviceApp::OtrDeviceApp(OtrConfig config, std::vector<Station> stations)
    : config_(std::move(config)),
      stations_(std::move(stations)),
      playback_(stations_)
{
}

int OtrDeviceApp::run()
{
#if OTR_USE_LVGL
    lv_init();
    if (!graphics_.initialize(config_.screen_width, config_.screen_height)) {
        lv_deinit();
        return 1;
    }

    if (!screen_.create(lv_screen_active())) {
        graphics_.shutdown();
        lv_deinit();
        return 1;
    }

    graphics_.setKeyCallback([this](std::uint32_t key, bool pressed) { onKey(key, pressed); });
    screen_.render(playback_);

    while (!quit_requested_ && !graphics_.shouldClose()) {
        playback_.update();
        screen_.render(playback_);
        (void)graphics_.frameDelta();
        lv_timer_handler();
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    graphics_.shutdown();
    lv_deinit();
    return 0;
#else
    (void)stations_;
    return 0;
#endif
}

void OtrDeviceApp::onKey(std::uint32_t key, bool pressed)
{
    if (!pressed) {
        return;
    }

    if (screen_.screensaverActive()) {
        if (key == device_key::Key8) {
            screen_.toggleScreensaver();
        } else {
            screen_.noteActivity();
        }
        return;
    }

    screen_.noteActivity();

    if (screen_.settingsVisible()) {
        if (screen_.handleSettingsKey(key, playback_)) {
            return;
        }
        return;
    }

    if (key == device_key::Key8) {
        screen_.toggleScreensaver();
        return;
    }
    if (key == device_key::Menu) {
        screen_.showSettings(true);
        return;
    }
    if (key == device_key::Escape && playback_.snapshot().state == PlaybackState::Stopped) {
        quit_requested_ = true;
        return;
    }
    if (key == device_key::Escape) {
        playback_.stop();
        return;
    }
    if (controller_.handleKey(key, playback_)) {
        return;
    }
}

}  // namespace otr
