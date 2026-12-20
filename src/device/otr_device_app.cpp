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
    battery_snapshot_ = battery_monitor_.poll();
    last_battery_poll_ = std::chrono::steady_clock::now();
    screen_.render(playback_, battery_snapshot_);

    while (!quit_requested_ && !graphics_.shouldClose()) {
        playback_.update();
        pollBatteryIfDue();
        screen_.render(playback_, battery_snapshot_);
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

void OtrDeviceApp::pollBatteryIfDue()
{
    const auto now = std::chrono::steady_clock::now();
    if (last_battery_poll_.time_since_epoch().count() == 0 ||
        now - last_battery_poll_ >= std::chrono::seconds(2)) {
        battery_snapshot_ = battery_monitor_.poll();
        last_battery_poll_ = now;
    }
}

void OtrDeviceApp::onKey(std::uint32_t key, bool pressed)
{
    if (screen_.gameActive()) {
        screen_.handleTetrisKey(key, pressed);
        return;
    }
    if (!pressed) {
        return;
    }

    if (key == device_key::Games) {
        screen_.openTetris();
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

    if (screen_.helpVisible()) {
        screen_.handleHelpKey(key);
        return;
    }

    if (screen_.deleteConfirmVisible()) {
        screen_.handleDeleteConfirmKey(key, playback_);
        return;
    }

    if (screen_.searchVisible()) {
        if (screen_.handleSearchKey(key, playback_)) {
            return;
        }
        return;
    }

    if (screen_.qrOverlayVisible()) {
        screen_.handleQrOverlayKey(key);
        return;
    }

    if (screen_.settingsVisible()) {
        if (screen_.handleSettingsKey(key, playback_)) {
            return;
        }
        return;
    }

    if (key == device_key::Backspace) {
        screen_.requestDelete(playback_);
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
    if (key == 'j' || key == 'J') {
        screen_.openQuickSearch();
        return;
    }
    if (key == 'h' || key == 'H') {
        screen_.toggleHelp();
        return;
    }
    if (key == 'g' || key == 'G') {
        screen_.openTetris();
        return;
    }
    if (key == device_key::Left || key == 'z' || key == 'Z') {
        screen_.cycleView(-1);
        return;
    }
    if (key == device_key::Right || key == 'c' || key == 'C') {
        screen_.cycleView(1);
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
