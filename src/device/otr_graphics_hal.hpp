#pragma once

#include <cstdint>
#include <functional>

#if OTR_USE_LVGL
#include <lvgl.h>

#include <string>
#endif

namespace otr {

class OtrGraphicsHal {
public:
    using KeyCallback = std::function<void(std::uint32_t key, bool pressed)>;

    ~OtrGraphicsHal();

    bool initialize(int logical_width, int logical_height);
    void shutdown();
    float frameDelta();
    void setKeyCallback(KeyCallback callback);
    int logicalWidth() const noexcept;
    int logicalHeight() const noexcept;
    bool shouldClose() const noexcept;

private:
    int logical_width_ = 0;
    int logical_height_ = 0;
    bool initialized_ = false;
    KeyCallback key_callback_;

#if OTR_USE_LVGL
    lv_display_t* display_ = nullptr;
    lv_indev_t* mouse_ = nullptr;
    lv_indev_t* keyboard_ = nullptr;
    std::uint32_t last_frame_tick_ = 0;
    int input_fd_ = -1;
    std::string input_path_;
    bool shift_pressed_ = false;
    std::uint16_t active_key_code_ = 0;
    std::uint32_t active_mapped_key_ = 0;

    static void desktopKeyboardEvent(lv_event_t* event);
    void handleDesktopKey(lv_indev_t* indev);
    bool ensureDeviceInput();
    void pollDeviceInput();
    static std::uint32_t mapLinuxKey(std::uint16_t code, bool shift_pressed);
    static std::string discoverInputDevice();
#endif
};

}  // namespace otr
