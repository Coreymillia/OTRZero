#include "device/otr_graphics_hal.hpp"

#if OTR_USE_LVGL
#include "ui/device_keys.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <cstdio>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <utility>

#if OTR_USE_SDL
#include "src/drivers/sdl/lv_sdl_keyboard.h"
#include "src/drivers/sdl/lv_sdl_mouse.h"
#include "src/drivers/sdl/lv_sdl_window.h"
#elif LV_USE_LINUX_FBDEV
#include "src/drivers/display/fb/lv_linux_fbdev.h"
#endif

#include <lvgl.h>
#endif

namespace otr {
namespace {

#if OTR_USE_LVGL
#ifndef BITS_PER_LONG
#define BITS_PER_LONG (8 * static_cast<int>(sizeof(long)))
#endif
#ifndef NBITS
#define NBITS(x) (((x) + BITS_PER_LONG - 1) / BITS_PER_LONG)
#endif
#ifndef TEST_BIT
#define TEST_BIT(bit, arr) ((arr)[(bit) / BITS_PER_LONG] & (1UL << ((bit) % BITS_PER_LONG)))
#endif

bool testInputDevice(const char* path)
{
    if (!path || !path[0]) {
        return false;
    }

    const int fd = ::open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        return false;
    }

    unsigned long evbits[NBITS(EV_MAX)] = {0};
    if (::ioctl(fd, EVIOCGBIT(0, sizeof(evbits)), evbits) < 0) {
        ::close(fd);
        return false;
    }
    if (!TEST_BIT(EV_KEY, evbits) || TEST_BIT(EV_REL, evbits)) {
        ::close(fd);
        return false;
    }

    unsigned long keybits[NBITS(KEY_MAX)] = {0};
    const bool supported = ::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keybits)), keybits) >= 0 &&
                           (TEST_BIT(KEY_ENTER, keybits) || TEST_BIT(KEY_ESC, keybits));
    ::close(fd);
    return supported;
}
#endif

}  // namespace

OtrGraphicsHal::~OtrGraphicsHal() { shutdown(); }

bool OtrGraphicsHal::initialize(int logical_width, int logical_height)
{
    logical_width_ = logical_width;
    logical_height_ = logical_height;

#if OTR_USE_LVGL
    if (logical_width <= 0 || logical_height <= 0) {
        std::fprintf(stderr, "OTR graphics: invalid logical display %dx%d\n", logical_width, logical_height);
        return false;
    }

#if OTR_USE_SDL
    display_ = lv_sdl_window_create(logical_width, logical_height);
    if (!display_) {
        std::fprintf(stderr, "OTR graphics: failed to create LVGL SDL display\n");
        return false;
    }
    const char* title = std::getenv("LV_SDL_WINDOW_TITLE");
    lv_sdl_window_set_title(display_, title && title[0] ? title : "OTRZero");
    lv_sdl_window_set_resizeable(display_, false);
    mouse_ = lv_sdl_mouse_create();
    if (mouse_) {
        lv_indev_set_display(mouse_, display_);
    }
    keyboard_ = lv_sdl_keyboard_create();
    if (keyboard_) {
        lv_indev_set_display(keyboard_, display_);
        lv_indev_add_event_cb(keyboard_, desktopKeyboardEvent, LV_EVENT_KEY, this);
    }
    std::fprintf(stderr, "OTR graphics: LVGL SDL display %dx%d\n", logical_width, logical_height);
#elif LV_USE_LINUX_FBDEV
    display_ = lv_linux_fbdev_create();
    if (!display_) {
        std::fprintf(stderr, "OTR graphics: failed to create LVGL framebuffer display\n");
        return false;
    }
    const char* device = std::getenv("LV_LINUX_FBDEV_DEVICE");
    lv_linux_fbdev_set_file(display_, device && device[0] ? device : "/dev/fb0");
    std::fprintf(stderr, "OTR graphics: LVGL framebuffer display %dx%d\n", logical_width, logical_height);
#else
    spdlog::error("OTR graphics: no LVGL display backend enabled");
    return false;
#endif

    lv_display_set_default(display_);
    last_frame_tick_ = lv_tick_get();
    initialized_ = true;
    return true;
#else
    (void)logical_width;
    (void)logical_height;
    initialized_ = true;
    return true;
#endif
}

void OtrGraphicsHal::shutdown()
{
#if OTR_USE_LVGL
    if (!initialized_) {
        return;
    }
    initialized_ = false;

    if (input_fd_ >= 0) {
        ::close(input_fd_);
        input_fd_ = -1;
    }
    input_path_.clear();
    shift_pressed_ = false;
    active_key_code_ = 0;
    active_mapped_key_ = 0;

    if (keyboard_) {
        lv_indev_delete(keyboard_);
        keyboard_ = nullptr;
    }
    if (mouse_) {
        lv_indev_delete(mouse_);
        mouse_ = nullptr;
    }
    if (display_) {
        lv_display_delete(display_);
        display_ = nullptr;
    }
#else
    initialized_ = false;
#endif
}

float OtrGraphicsHal::frameDelta()
{
#if OTR_USE_LVGL
    pollDeviceInput();
    const std::uint32_t now = lv_tick_get();
    const std::uint32_t elapsed = lv_tick_elaps(last_frame_tick_);
    last_frame_tick_ = now;
    return std::clamp(static_cast<float>(elapsed) / 1000.0f, 0.0f, 1.0f / 15.0f);
#else
    return 0.0f;
#endif
}

void OtrGraphicsHal::setKeyCallback(KeyCallback callback) { key_callback_ = std::move(callback); }

int OtrGraphicsHal::logicalWidth() const noexcept { return logical_width_; }

int OtrGraphicsHal::logicalHeight() const noexcept { return logical_height_; }

bool OtrGraphicsHal::shouldClose() const noexcept { return !initialized_; }

#if OTR_USE_LVGL
void OtrGraphicsHal::desktopKeyboardEvent(lv_event_t* event)
{
    auto* self = static_cast<OtrGraphicsHal*>(lv_event_get_user_data(event));
    auto* indev = static_cast<lv_indev_t*>(lv_event_get_target(event));
    if (!self || !indev) {
        return;
    }
    self->handleDesktopKey(indev);
}

void OtrGraphicsHal::handleDesktopKey(lv_indev_t* indev)
{
    if (!key_callback_) {
        return;
    }

    const std::uint32_t key = lv_indev_get_key(indev);
    std::uint32_t mapped = 0;
    switch (key) {
        case LV_KEY_UP: mapped = device_key::Up; break;
        case LV_KEY_DOWN: mapped = device_key::Down; break;
        case LV_KEY_LEFT: mapped = device_key::Left; break;
        case LV_KEY_RIGHT: mapped = device_key::Right; break;
        case LV_KEY_ENTER: mapped = device_key::Enter; break;
        case LV_KEY_ESC: mapped = device_key::Escape; break;
        case LV_KEY_BACKSPACE: mapped = device_key::Backspace; break;
        case '\t': mapped = device_key::Menu; break;
        default:
            if (key >= 32 && key <= 126) {
                mapped = key;
            } else {
                return;
            }
            break;
    }
    key_callback_(mapped, lv_indev_get_state(static_cast<lv_indev_t*>(indev)) == LV_INDEV_STATE_PRESSED);
}

std::uint32_t OtrGraphicsHal::mapLinuxKey(std::uint16_t code, bool shift_pressed)
{
    switch (code) {
        case KEY_UP: return device_key::Up;
        case KEY_DOWN: return device_key::Down;
        case KEY_LEFT: return device_key::Left;
        case KEY_RIGHT: return device_key::Right;
        case KEY_ENTER: return device_key::Enter;
        case KEY_ESC: return device_key::Escape;
        case KEY_BACKSPACE: return device_key::Backspace;
        case KEY_TAB: return device_key::Menu;
        case KEY_BRIGHTNESSDOWN: return device_key::Games;
        case KEY_SPACE: return ' ';
        case KEY_1: return shift_pressed ? '!' : '1';
        case KEY_2: return shift_pressed ? '@' : '2';
        case KEY_3: return shift_pressed ? '#' : '3';
        case KEY_4: return shift_pressed ? '$' : '4';
        case KEY_5: return shift_pressed ? '%' : '5';
        case KEY_6: return shift_pressed ? '^' : '6';
        case KEY_7: return shift_pressed ? '&' : '7';
        case KEY_8: return shift_pressed ? '*' : '8';
        case KEY_9: return shift_pressed ? '(' : '9';
        case KEY_0: return shift_pressed ? ')' : '0';
        case KEY_MINUS: return shift_pressed ? '_' : '-';
        case KEY_EQUAL: return shift_pressed ? '+' : '=';
        case KEY_LEFTBRACE: return shift_pressed ? '{' : '[';
        case KEY_RIGHTBRACE: return shift_pressed ? '}' : ']';
        case KEY_BACKSLASH: return shift_pressed ? '|' : '\\';
        case KEY_SEMICOLON: return shift_pressed ? ':' : ';';
        case KEY_APOSTROPHE: return shift_pressed ? '"' : '\'';
        case KEY_GRAVE: return shift_pressed ? '~' : '`';
        case KEY_COMMA: return shift_pressed ? '<' : ',';
        case KEY_DOT: return shift_pressed ? '>' : '.';
        case KEY_SLASH: return shift_pressed ? '?' : '/';
        case KEY_A: return shift_pressed ? 'A' : 'a';
        case KEY_B: return shift_pressed ? 'B' : 'b';
        case KEY_C: return shift_pressed ? 'C' : 'c';
        case KEY_D: return shift_pressed ? 'D' : 'd';
        case KEY_E: return shift_pressed ? 'E' : 'e';
        case KEY_F: return shift_pressed ? 'F' : 'f';
        case KEY_G: return shift_pressed ? 'G' : 'g';
        case KEY_H: return shift_pressed ? 'H' : 'h';
        case KEY_I: return shift_pressed ? 'I' : 'i';
        case KEY_J: return shift_pressed ? 'J' : 'j';
        case KEY_K: return shift_pressed ? 'K' : 'k';
        case KEY_L: return shift_pressed ? 'L' : 'l';
        case KEY_M: return shift_pressed ? 'M' : 'm';
        case KEY_N: return shift_pressed ? 'N' : 'n';
        case KEY_O: return shift_pressed ? 'O' : 'o';
        case KEY_P: return shift_pressed ? 'P' : 'p';
        case KEY_Q: return shift_pressed ? 'Q' : 'q';
        case KEY_R: return shift_pressed ? 'R' : 'r';
        case KEY_S: return shift_pressed ? 'S' : 's';
        case KEY_T: return shift_pressed ? 'T' : 't';
        case KEY_U: return shift_pressed ? 'U' : 'u';
        case KEY_V: return shift_pressed ? 'V' : 'v';
        case KEY_W: return shift_pressed ? 'W' : 'w';
        case KEY_X: return shift_pressed ? 'X' : 'x';
        case KEY_Y: return shift_pressed ? 'Y' : 'y';
        case KEY_Z: return shift_pressed ? 'Z' : 'z';
        default: return 0;
    }
}

std::string OtrGraphicsHal::discoverInputDevice()
{
    const char* env = std::getenv("INPUT_DEV");
    if (env && env[0]) {
        if (testInputDevice(env)) {
            return env;
        }
        std::fprintf(stderr, "OTR graphics: INPUT_DEV=%s is not a keypad-style evdev device\n", env);
    }

    const char* stable = "/dev/input/by-path/platform-3f804000.i2c-event";
    if (::access(stable, R_OK) == 0 && testInputDevice(stable)) {
        return stable;
    }

    DIR* dir = ::opendir("/dev/input");
    if (!dir) {
        return {};
    }

    std::string selected;
    for (dirent* entry = ::readdir(dir); entry != nullptr; entry = ::readdir(dir)) {
        if (std::strncmp(entry->d_name, "event", 5) != 0) {
            continue;
        }
        std::string path = std::string("/dev/input/") + entry->d_name;
        if (testInputDevice(path.c_str())) {
            selected = std::move(path);
            break;
        }
    }
    ::closedir(dir);
    return selected;
}

bool OtrGraphicsHal::ensureDeviceInput()
{
    if (input_fd_ >= 0) {
        return true;
    }

    if (input_path_.empty()) {
        input_path_ = discoverInputDevice();
        if (input_path_.empty()) {
            return false;
        }
        std::fprintf(stderr, "OTR graphics: using evdev keypad %s\n", input_path_.c_str());
    }

    input_fd_ = ::open(input_path_.c_str(), O_RDONLY | O_NONBLOCK);
    if (input_fd_ < 0) {
        std::fprintf(stderr, "OTR graphics: failed to open %s: %s\n", input_path_.c_str(), std::strerror(errno));
        input_path_.clear();
        shift_pressed_ = false;
        return false;
    }

    return true;
}

void OtrGraphicsHal::pollDeviceInput()
{
    if (!key_callback_) {
        return;
    }

    if (!ensureDeviceInput()) {
        return;
    }

    input_event ev;
    while (true) {
        const ssize_t nread = ::read(input_fd_, &ev, sizeof(ev));
        if (nread == static_cast<ssize_t>(sizeof(ev))) {
            if (ev.type != EV_KEY) {
                continue;
            }
            if (ev.code == KEY_LEFTSHIFT || ev.code == KEY_RIGHTSHIFT) {
                shift_pressed_ = ev.value != 0;
                continue;
            }
            if (ev.value == 2) {
                continue;
            }
            if (ev.value == 0) {
                if (active_key_code_ != 0 && ev.code == active_key_code_) {
                    const std::uint32_t mapped = active_mapped_key_;
                    active_key_code_ = 0;
                    active_mapped_key_ = 0;
                    if (mapped != 0) {
                        key_callback_(mapped, false);
                    }
                }
                continue;
            }
            const std::uint32_t mapped = mapLinuxKey(ev.code, shift_pressed_);
            if (mapped != 0) {
                active_key_code_ = ev.code;
                active_mapped_key_ = mapped;
                key_callback_(mapped, true);
            }
            continue;
        }
        if (nread < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return;
        }
        if (nread < 0 && errno == EINTR) {
            continue;
        }

        if (nread != 0) {
            std::fprintf(stderr, "OTR graphics: evdev keypad disconnected\n");
        }
        ::close(input_fd_);
        input_fd_ = -1;
        input_path_.clear();
        shift_pressed_ = false;
        active_key_code_ = 0;
        active_mapped_key_ = 0;
        return;
    }
}
#endif

}  // namespace otr
