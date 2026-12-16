#include "device/otr_device_screen.hpp"

#include "ui/device_keys.hpp"

#include <lvgl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>

namespace otr {
namespace {

constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 170;
constexpr int kHeaderHeight = 28;
constexpr int kListX = 8;
constexpr int kListY = 36;
constexpr int kListWidth = 304;
constexpr int kRowHeight = 17;
constexpr int kRowGap = 5;
constexpr int kVolumeOverlayWidth = 150;
constexpr int kVolumeOverlayHeight = 28;
constexpr int kVolumeMax = 100;
constexpr int kSettingsPanelWidth = 214;
constexpr int kSettingsPanelHeight = 160;
constexpr int kRadioPanelWidth = 290;
constexpr int kRadioPanelHeight = 96;
constexpr int kSearchPanelWidth = 288;
constexpr int kSearchPanelHeight = 116;
constexpr int kSearchResultsPanelWidth = 304;
constexpr int kSearchResultsPanelHeight = 140;
constexpr int kSearchRowHeight = 15;
constexpr int kSearchRowGap = 2;
constexpr int kSearchMaxQueryLength = 80;

struct ThemeColors {
    std::uint32_t background;
    std::uint32_t header;
    std::uint32_t accent;
    std::uint32_t panel;
    std::uint32_t panel_border;
    std::uint32_t text;
    std::uint32_t subdued;
    std::uint32_t row;
    std::uint32_t row_active;
    std::uint32_t overlay;
    std::uint32_t dial;
    std::uint32_t knob;
    std::uint32_t bar_main;
    std::uint32_t bar_indicator;
};

struct ThemeInfo {
    const char* name;
    ThemeColors colors;
};

lv_color_t colorFromHex(std::uint32_t value)
{
    return lv_color_hex(value);
}

const ThemeInfo& themeInfo(OtrDeviceScreen::ThemePreset theme)
{
    static constexpr std::array<ThemeInfo, 6> themes{{
        {"Console", {0x18110d, 0x4b2d1f, 0xd8a24a, 0x241813, 0x6a472b, 0xf4e7cf, 0xc0a17c, 0x2a1d17,
                      0x4d3626, 0x221711, 0x3a2a1f, 0x9b6a3b, 0x3a2a1f, 0xd8a24a}},
        {"Classic", {0x101418, 0x184b78, 0x8fe3ff, 0x0f1c26, 0x3a6f98, 0xffffff, 0x9fa7b2, 0x14181d,
                      0x245a7a, 0x0f1c26, 0x203040, 0x173042, 0x203040, 0x8fe3ff}},
        {"Amber", {0x1c1208, 0x7c4a12, 0xffc24d, 0x2e1d0f, 0x8c5b1c, 0xfff5df, 0xd0b38a, 0x2b1a10,
                    0x6a4416, 0x2a1a0d, 0x4a3420, 0x7d4a12, 0x4a3420, 0xffc24d}},
        {"Forest", {0x0f160f, 0x2e6a39, 0xa8e6a2, 0x16241a, 0x3d7a49, 0xf6fff4, 0xa9b9ab, 0x151d16,
                     0x245a2e, 0x132119, 0x274031, 0x2a6a38, 0x274031, 0xa8e6a2}},
        {"Indigo", {0x121420, 0x4d59a8, 0xb9bfff, 0x1a1f32, 0x6268b6, 0xf5f7ff, 0xb4bacd, 0x171c29,
                     0x36457f, 0x171d2f, 0x24314d, 0x4d59a8, 0x24314d, 0xb9bfff}},
        {"Rose", {0x1c1015, 0x8a3d57, 0xffbfd4, 0x27131b, 0xa05573, 0xfff2f6, 0xc7a2ae, 0x25161b,
                   0x6d2d47, 0x25131a, 0x432131, 0x8a3d57, 0x432131, 0xffbfd4}},
    }};

    return themes.at(static_cast<std::size_t>(theme));
}

}  // namespace

const char* OtrDeviceScreen::stateLabel(PlaybackState state)
{
    switch (state) {
        case PlaybackState::Playing: return "PLAYING";
        case PlaybackState::Paused: return "PAUSED";
        case PlaybackState::Stopped: return "STOPPED";
        case PlaybackState::Error: return "ERROR";
    }
    return "UNKNOWN";
}

const char* OtrDeviceScreen::viewName(ViewMode view)
{
    switch (view) {
        case ViewMode::List: return "List";
        case ViewMode::Radio: return "Radio";
    }
    return "Unknown";
}

const char* OtrDeviceScreen::themeName(ThemePreset theme)
{
    return themeInfo(theme).name;
}

const char* OtrDeviceScreen::screensaverModeName(ScreensaverMode mode)
{
    switch (mode) {
        case ScreensaverMode::Off: return "Off";
        case ScreensaverMode::Wave: return "Wave";
        case ScreensaverMode::Matrix: return "Matrix";
        case ScreensaverMode::Orbit: return "Orbit";
        case ScreensaverMode::Bounce: return "Bounce";
        case ScreensaverMode::RetroGeometry: return "Retro";
    }
    return "Wave";
}

const char* OtrDeviceScreen::timeoutName(ScreensaverTimeout timeout)
{
    switch (timeout) {
        case ScreensaverTimeout::Off: return "Off";
        case ScreensaverTimeout::Seconds15: return "15s";
        case ScreensaverTimeout::Seconds30: return "30s";
        case ScreensaverTimeout::Minutes1: return "1m";
        case ScreensaverTimeout::Minutes5: return "5m";
    }
    return "Off";
}

std::chrono::milliseconds OtrDeviceScreen::timeoutDuration(ScreensaverTimeout timeout)
{
    switch (timeout) {
        case ScreensaverTimeout::Off: return std::chrono::milliseconds(0);
        case ScreensaverTimeout::Seconds15: return std::chrono::seconds(15);
        case ScreensaverTimeout::Seconds30: return std::chrono::seconds(30);
        case ScreensaverTimeout::Minutes1: return std::chrono::minutes(1);
        case ScreensaverTimeout::Minutes5: return std::chrono::minutes(5);
    }
    return std::chrono::milliseconds(0);
}

bool OtrDeviceScreen::create(lv_obj_t* parent)
{
    if (!parent) {
        return false;
    }

    destroy();
    noteActivity();

    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, kScreenWidth, kScreenHeight);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);

    header_ = lv_obj_create(root_);
    lv_obj_remove_style_all(header_);
    lv_obj_set_size(header_, kScreenWidth, kHeaderHeight);
    lv_obj_clear_flag(header_, LV_OBJ_FLAG_SCROLLABLE);

    title_ = lv_label_create(header_);
    lv_label_set_text(title_, "OTRZero");
    lv_obj_set_style_text_font(title_, &lv_font_montserrat_16, 0);
    lv_obj_set_pos(title_, 10, 6);

    state_ = lv_label_create(header_);
    lv_label_set_text(state_, "STOPPED");
    lv_obj_set_style_text_font(state_, &lv_font_montserrat_10, 0);
    lv_obj_set_pos(state_, 124, 8);

    battery_frame_ = lv_obj_create(header_);
    lv_obj_remove_style_all(battery_frame_);
    lv_obj_set_size(battery_frame_, 22, 10);
    lv_obj_set_pos(battery_frame_, 182, 8);
    lv_obj_set_style_radius(battery_frame_, 2, 0);
    lv_obj_set_style_border_width(battery_frame_, 1, 0);
    lv_obj_set_style_pad_all(battery_frame_, 0, 0);
    lv_obj_clear_flag(battery_frame_, LV_OBJ_FLAG_SCROLLABLE);

    battery_fill_ = lv_obj_create(battery_frame_);
    lv_obj_remove_style_all(battery_fill_);
    lv_obj_set_pos(battery_fill_, 1, 1);
    lv_obj_set_size(battery_fill_, 12, 8);
    lv_obj_set_style_radius(battery_fill_, 1, 0);
    lv_obj_set_style_bg_opa(battery_fill_, LV_OPA_COVER, 0);

    battery_tip_ = lv_obj_create(header_);
    lv_obj_remove_style_all(battery_tip_);
    lv_obj_set_pos(battery_tip_, 204, 11);
    lv_obj_set_size(battery_tip_, 3, 4);
    lv_obj_set_style_radius(battery_tip_, 1, 0);
    lv_obj_set_style_bg_opa(battery_tip_, LV_OPA_COVER, 0);

    battery_label_ = lv_label_create(header_);
    lv_label_set_text(battery_label_, "--");
    lv_obj_set_style_text_font(battery_label_, &lv_font_montserrat_10, 0);
    lv_obj_set_pos(battery_label_, 210, 6);

    battery_charge_ = lv_label_create(header_);
    lv_label_set_text(battery_charge_, "+");
    lv_obj_set_style_text_font(battery_charge_, &lv_font_montserrat_10, 0);
    lv_obj_set_pos(battery_charge_, 236, 6);

    settings_button_ = lv_button_create(header_);
    lv_obj_set_size(settings_button_, 40, 18);
    lv_obj_set_pos(settings_button_, 272, 5);
    lv_obj_set_style_radius(settings_button_, 4, 0);
    lv_obj_set_style_border_width(settings_button_, 1, 0);
    lv_obj_add_event_cb(settings_button_, settingsButtonEvent, LV_EVENT_CLICKED, this);

    settings_button_label_ = lv_label_create(settings_button_);
    lv_label_set_text(settings_button_label_, "SET");
    lv_obj_set_style_text_font(settings_button_label_, &lv_font_montserrat_10, 0);
    lv_obj_center(settings_button_label_);

    settings_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(settings_panel_);
    lv_obj_set_size(settings_panel_, kSettingsPanelWidth, kSettingsPanelHeight);
    lv_obj_set_style_radius(settings_panel_, 8, 0);
    lv_obj_set_style_border_width(settings_panel_, 1, 0);
    lv_obj_set_style_pad_all(settings_panel_, 8, 0);
    lv_obj_clear_flag(settings_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(settings_panel_, LV_OBJ_FLAG_HIDDEN);

    settings_title_ = lv_label_create(settings_panel_);
    lv_label_set_text(settings_title_, "Settings");
    lv_obj_set_style_text_font(settings_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(settings_title_, LV_ALIGN_TOP_LEFT, 0, 0);

    settings_view_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_view_row_);
    lv_obj_set_size(settings_view_row_, 190, 14);
    lv_obj_align(settings_view_row_, LV_ALIGN_TOP_LEFT, 0, 16);
    lv_obj_set_style_radius(settings_view_row_, 4, 0);
    lv_obj_set_style_border_width(settings_view_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_view_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_view_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_view_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_view_row_, 1, 0);
    lv_obj_clear_flag(settings_view_row_, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* view_label = lv_label_create(settings_view_row_);
    lv_label_set_text(view_label, "View");
    lv_obj_set_style_text_font(view_label, &lv_font_montserrat_10, 0);
    lv_obj_align(view_label, LV_ALIGN_LEFT_MID, 0, 0);

    settings_view_value_ = lv_label_create(settings_view_row_);
    lv_label_set_text(settings_view_value_, "List");
    lv_obj_set_style_text_font(settings_view_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_view_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_theme_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_theme_row_);
    lv_obj_set_size(settings_theme_row_, 198, 14);
    lv_obj_align(settings_theme_row_, LV_ALIGN_TOP_LEFT, 0, 32);
    lv_obj_set_style_radius(settings_theme_row_, 4, 0);
    lv_obj_set_style_border_width(settings_theme_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_theme_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_theme_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_theme_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_theme_row_, 1, 0);
    lv_obj_clear_flag(settings_theme_row_, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* theme_label = lv_label_create(settings_theme_row_);
    lv_label_set_text(theme_label, "Theme");
    lv_obj_set_style_text_font(theme_label, &lv_font_montserrat_10, 0);
    lv_obj_align(theme_label, LV_ALIGN_LEFT_MID, 0, 0);

    settings_theme_value_ = lv_label_create(settings_theme_row_);
    lv_label_set_text(settings_theme_value_, "Console");
    lv_obj_set_style_text_font(settings_theme_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_theme_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_screensaver_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_screensaver_row_);
    lv_obj_set_size(settings_screensaver_row_, 198, 14);
    lv_obj_align(settings_screensaver_row_, LV_ALIGN_TOP_LEFT, 0, 48);
    lv_obj_set_style_radius(settings_screensaver_row_, 4, 0);
    lv_obj_set_style_border_width(settings_screensaver_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_screensaver_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_screensaver_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_screensaver_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_screensaver_row_, 1, 0);
    lv_obj_clear_flag(settings_screensaver_row_, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* screensaver_label = lv_label_create(settings_screensaver_row_);
    lv_label_set_text(screensaver_label, "Saver");
    lv_obj_set_style_text_font(screensaver_label, &lv_font_montserrat_10, 0);
    lv_obj_align(screensaver_label, LV_ALIGN_LEFT_MID, 0, 0);

    settings_screensaver_value_ = lv_label_create(settings_screensaver_row_);
    lv_label_set_text(settings_screensaver_value_, "Wave");
    lv_obj_set_style_text_font(settings_screensaver_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_screensaver_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_timeout_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_timeout_row_);
    lv_obj_set_size(settings_timeout_row_, 198, 14);
    lv_obj_align(settings_timeout_row_, LV_ALIGN_TOP_LEFT, 0, 64);
    lv_obj_set_style_radius(settings_timeout_row_, 4, 0);
    lv_obj_set_style_border_width(settings_timeout_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_timeout_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_timeout_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_timeout_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_timeout_row_, 1, 0);
    lv_obj_clear_flag(settings_timeout_row_, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* timeout_label = lv_label_create(settings_timeout_row_);
    lv_label_set_text(timeout_label, "Timeout");
    lv_obj_set_style_text_font(timeout_label, &lv_font_montserrat_10, 0);
    lv_obj_align(timeout_label, LV_ALIGN_LEFT_MID, 0, 0);

    settings_timeout_value_ = lv_label_create(settings_timeout_row_);
    lv_label_set_text(settings_timeout_value_, "30s");
    lv_obj_set_style_text_font(settings_timeout_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_timeout_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_url_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_url_row_);
    lv_obj_set_size(settings_url_row_, 198, 18);
    lv_obj_align(settings_url_row_, LV_ALIGN_TOP_LEFT, 0, 80);
    lv_obj_set_style_radius(settings_url_row_, 4, 0);
    lv_obj_set_style_border_width(settings_url_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_url_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_url_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_url_row_, 2, 0);
    lv_obj_set_style_pad_bottom(settings_url_row_, 2, 0);
    lv_obj_clear_flag(settings_url_row_, LV_OBJ_FLAG_SCROLLABLE);

    settings_url_label_ = lv_label_create(settings_url_row_);
    lv_label_set_text(settings_url_label_, "URL");
    lv_obj_set_style_text_font(settings_url_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_url_label_, LV_ALIGN_LEFT_MID, 0, 0);

    settings_url_value_ = lv_label_create(settings_url_row_);
    lv_label_set_text(settings_url_value_, "Press Enter to type");
    lv_obj_set_style_text_font(settings_url_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_url_value_, LV_ALIGN_LEFT_MID, 30, 0);

    settings_url_editor_ = lv_textarea_create(settings_url_row_);
    lv_textarea_set_one_line(settings_url_editor_, true);
    lv_textarea_set_max_length(settings_url_editor_, 255);
    lv_textarea_set_placeholder_text(settings_url_editor_, "Type a stream URL here");
    lv_obj_set_size(settings_url_editor_, 152, 14);
    lv_obj_align(settings_url_editor_, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_text_font(settings_url_editor_, &lv_font_montserrat_10, 0);
    lv_obj_set_style_radius(settings_url_editor_, 4, 0);
    lv_obj_set_style_pad_left(settings_url_editor_, 4, 0);
    lv_obj_set_style_pad_right(settings_url_editor_, 4, 0);
    lv_obj_set_style_pad_top(settings_url_editor_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_url_editor_, 1, 0);

    settings_search_row_ = lv_obj_create(settings_panel_);
    lv_obj_remove_style_all(settings_search_row_);
    lv_obj_set_size(settings_search_row_, 198, 16);
    lv_obj_align(settings_search_row_, LV_ALIGN_TOP_LEFT, 0, 100);
    lv_obj_set_style_radius(settings_search_row_, 4, 0);
    lv_obj_set_style_border_width(settings_search_row_, 1, 0);
    lv_obj_set_style_pad_left(settings_search_row_, 4, 0);
    lv_obj_set_style_pad_right(settings_search_row_, 4, 0);
    lv_obj_set_style_pad_top(settings_search_row_, 1, 0);
    lv_obj_set_style_pad_bottom(settings_search_row_, 1, 0);
    lv_obj_clear_flag(settings_search_row_, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* search_label = lv_label_create(settings_search_row_);
    lv_label_set_text(search_label, "Search");
    lv_obj_set_style_text_font(search_label, &lv_font_montserrat_10, 0);
    lv_obj_align(search_label, LV_ALIGN_LEFT_MID, 0, 0);

    settings_search_value_ = lv_label_create(settings_search_row_);
    lv_label_set_text(settings_search_value_, "Radio Browser");
    lv_obj_set_style_text_font(settings_search_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_search_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    settings_status_ = lv_label_create(settings_panel_);
    lv_label_set_text(settings_status_, "Up/Down choose a row.");
    lv_label_set_long_mode(settings_status_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(settings_status_, 132);
    lv_obj_set_style_text_font(settings_status_, &lv_font_montserrat_10, 0);
    lv_obj_align(settings_status_, LV_ALIGN_TOP_LEFT, 0, 118);

    settings_close_ = lv_button_create(settings_panel_);
    lv_obj_set_size(settings_close_, 56, 18);
    lv_obj_align(settings_close_, LV_ALIGN_BOTTOM_RIGHT, 0, -2);
    lv_obj_set_style_radius(settings_close_, 4, 0);
    lv_obj_add_event_cb(settings_close_, settingsCloseEvent, LV_EVENT_CLICKED, this);

    settings_close_label_ = lv_label_create(settings_close_);
    lv_label_set_text(settings_close_label_, "Back");
    lv_obj_set_style_text_font(settings_close_label_, &lv_font_montserrat_10, 0);
    lv_obj_center(settings_close_label_);

    search_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(search_panel_);
    lv_obj_set_size(search_panel_, kSearchPanelWidth, kSearchPanelHeight);
    lv_obj_set_style_radius(search_panel_, 8, 0);
    lv_obj_set_style_border_width(search_panel_, 1, 0);
    lv_obj_set_style_pad_all(search_panel_, 6, 0);
    lv_obj_clear_flag(search_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(search_panel_, LV_OBJ_FLAG_HIDDEN);

    search_title_ = lv_label_create(search_panel_);
    lv_label_set_text(search_title_, "Find Stations");
    lv_obj_set_style_text_font(search_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(search_title_, LV_ALIGN_TOP_LEFT, 0, 0);

    search_query_row_ = lv_obj_create(search_panel_);
    lv_obj_remove_style_all(search_query_row_);
    lv_obj_set_size(search_query_row_, 264, 20);
    lv_obj_align(search_query_row_, LV_ALIGN_TOP_LEFT, 0, 16);
    lv_obj_set_style_radius(search_query_row_, 4, 0);
    lv_obj_set_style_border_width(search_query_row_, 1, 0);
    lv_obj_set_style_pad_left(search_query_row_, 4, 0);
    lv_obj_set_style_pad_right(search_query_row_, 4, 0);
    lv_obj_set_style_pad_top(search_query_row_, 2, 0);
    lv_obj_set_style_pad_bottom(search_query_row_, 2, 0);
    lv_obj_clear_flag(search_query_row_, LV_OBJ_FLAG_SCROLLABLE);

    search_query_label_ = lv_label_create(search_query_row_);
    lv_label_set_text(search_query_label_, "Query");
    lv_obj_set_style_text_font(search_query_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_query_label_, LV_ALIGN_LEFT_MID, 0, 0);

    search_query_value_ = lv_label_create(search_query_row_);
    lv_label_set_text(search_query_value_, "Type a station name");
    lv_label_set_long_mode(search_query_value_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(search_query_value_, 216);
    lv_obj_set_style_text_font(search_query_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_query_value_, LV_ALIGN_LEFT_MID, 42, 0);

    search_filter_row_ = lv_obj_create(search_panel_);
    lv_obj_remove_style_all(search_filter_row_);
    lv_obj_set_size(search_filter_row_, 264, 18);
    lv_obj_align(search_filter_row_, LV_ALIGN_TOP_LEFT, 0, 40);
    lv_obj_set_style_radius(search_filter_row_, 4, 0);
    lv_obj_set_style_border_width(search_filter_row_, 1, 0);
    lv_obj_set_style_pad_left(search_filter_row_, 4, 0);
    lv_obj_set_style_pad_right(search_filter_row_, 4, 0);
    lv_obj_set_style_pad_top(search_filter_row_, 2, 0);
    lv_obj_set_style_pad_bottom(search_filter_row_, 2, 0);
    lv_obj_clear_flag(search_filter_row_, LV_OBJ_FLAG_SCROLLABLE);

    search_filter_label_ = lv_label_create(search_filter_row_);
    lv_label_set_text(search_filter_label_, "Filter");
    lv_obj_set_style_text_font(search_filter_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_filter_label_, LV_ALIGN_LEFT_MID, 0, 0);

    search_filter_value_ = lv_label_create(search_filter_row_);
    lv_label_set_text(search_filter_value_, "OTR tag");
    lv_obj_set_style_text_font(search_filter_value_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_filter_value_, LV_ALIGN_RIGHT_MID, 0, 0);

    search_hint_ = lv_label_create(search_panel_);
    lv_label_set_text(search_hint_, "Up/Down row   Enter search   Esc back");
    lv_obj_set_style_text_font(search_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_hint_, LV_ALIGN_TOP_LEFT, 0, 62);

    search_status_ = lv_label_create(search_panel_);
    lv_label_set_text(search_status_, "Ready.");
    lv_label_set_long_mode(search_status_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(search_status_, 264);
    lv_obj_set_style_text_font(search_status_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_status_, LV_ALIGN_TOP_LEFT, 0, 78);

    search_results_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(search_results_panel_);
    lv_obj_set_size(search_results_panel_, kSearchResultsPanelWidth, kSearchResultsPanelHeight);
    lv_obj_set_style_radius(search_results_panel_, 8, 0);
    lv_obj_set_style_border_width(search_results_panel_, 1, 0);
    lv_obj_set_style_pad_all(search_results_panel_, 4, 0);
    lv_obj_clear_flag(search_results_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(search_results_panel_, LV_OBJ_FLAG_HIDDEN);

    search_results_title_ = lv_label_create(search_results_panel_);
    lv_label_set_text(search_results_title_, "Search Results");
    lv_obj_set_style_text_font(search_results_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(search_results_title_, LV_ALIGN_TOP_LEFT, 0, 0);

    for (std::size_t i = 0; i < search_rows_.size(); ++i) {
        search_rows_[i].container = lv_obj_create(search_results_panel_);
        lv_obj_remove_style_all(search_rows_[i].container);
        lv_obj_set_width(search_rows_[i].container, 288);
        lv_obj_set_height(search_rows_[i].container, kSearchRowHeight);
        lv_obj_set_style_radius(search_rows_[i].container, 4, 0);
        lv_obj_set_style_border_width(search_rows_[i].container, 0, 0);
        lv_obj_clear_flag(search_rows_[i].container, LV_OBJ_FLAG_SCROLLABLE);

        search_rows_[i].index = lv_label_create(search_rows_[i].container);
        lv_obj_set_style_text_font(search_rows_[i].index, &lv_font_montserrat_10, 0);
        lv_obj_align(search_rows_[i].index, LV_ALIGN_LEFT_MID, 4, 0);

        search_rows_[i].name = lv_label_create(search_rows_[i].container);
        lv_label_set_long_mode(search_rows_[i].name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(search_rows_[i].name, &lv_font_montserrat_10, 0);
        lv_obj_align(search_rows_[i].name, LV_ALIGN_LEFT_MID, 26, 0);
        lv_obj_set_width(search_rows_[i].name, 258);
    }

    search_results_status_ = lv_label_create(search_results_panel_);
    lv_label_set_text(search_results_status_, "Enter: play   A: favorite   Esc: back");
    lv_label_set_long_mode(search_results_status_, LV_LABEL_LONG_DOT);
    lv_obj_set_width(search_results_status_, 288);
    lv_obj_set_style_text_font(search_results_status_, &lv_font_montserrat_10, 0);
    lv_obj_align(search_results_status_, LV_ALIGN_TOP_LEFT, 0, 118);

    delete_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(delete_panel_);
    lv_obj_set_size(delete_panel_, 260, 100);
    lv_obj_set_style_radius(delete_panel_, 8, 0);
    lv_obj_set_style_border_width(delete_panel_, 1, 0);
    lv_obj_set_style_pad_all(delete_panel_, 8, 0);
    lv_obj_clear_flag(delete_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(delete_panel_, LV_OBJ_FLAG_HIDDEN);

    delete_title_ = lv_label_create(delete_panel_);
    lv_label_set_text(delete_title_, "Delete Station?");
    lv_obj_set_style_text_font(delete_title_, &lv_font_montserrat_12, 0);
    lv_obj_align(delete_title_, LV_ALIGN_TOP_LEFT, 0, 0);

    delete_station_ = lv_label_create(delete_panel_);
    lv_label_set_text(delete_station_, "Station name");
    lv_label_set_long_mode(delete_station_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(delete_station_, 244);
    lv_obj_set_style_text_font(delete_station_, &lv_font_montserrat_10, 0);
    lv_obj_align(delete_station_, LV_ALIGN_TOP_LEFT, 0, 20);

    delete_hint_ = lv_label_create(delete_panel_);
    lv_label_set_text(delete_hint_, "Y: Delete    N / Esc: Cancel");
    lv_obj_set_style_text_font(delete_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(delete_hint_, LV_ALIGN_TOP_LEFT, 0, 66);

    station_ = lv_label_create(root_);
    lv_label_set_text(station_, "1940s Radio");
    lv_obj_set_style_text_font(station_, &lv_font_montserrat_14, 0);
    lv_obj_align(station_, LV_ALIGN_TOP_LEFT, 8, 31);

    radio_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(radio_panel_);
    lv_obj_set_size(radio_panel_, kRadioPanelWidth, kRadioPanelHeight);
    lv_obj_set_style_radius(radio_panel_, 10, 0);
    lv_obj_set_style_border_width(radio_panel_, 1, 0);
    lv_obj_set_style_pad_all(radio_panel_, 8, 0);
    lv_obj_clear_flag(radio_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(radio_panel_, LV_OBJ_FLAG_HIDDEN);

    radio_station_ = lv_label_create(radio_panel_);
    lv_label_set_text(radio_station_, "1940s Radio");
    lv_obj_set_style_text_font(radio_station_, &lv_font_montserrat_16, 0);
    lv_obj_align(radio_station_, LV_ALIGN_TOP_LEFT, 0, 0);

    radio_meta_ = lv_label_create(radio_panel_);
    lv_label_set_text(radio_meta_, "Tuned and ready");
    lv_obj_set_style_text_font(radio_meta_, &lv_font_montserrat_10, 0);
    lv_obj_align(radio_meta_, LV_ALIGN_TOP_LEFT, 0, 20);

    radio_hint_ = lv_label_create(radio_panel_);
    lv_label_set_text(radio_hint_, "Vintage console");
    lv_obj_set_style_text_font(radio_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(radio_hint_, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    screensaver_panel_ = lv_obj_create(root_);
    lv_obj_remove_style_all(screensaver_panel_);
    lv_obj_set_size(screensaver_panel_, kScreenWidth, kScreenHeight);
    lv_obj_clear_flag(screensaver_panel_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(screensaver_panel_, LV_OBJ_FLAG_HIDDEN);

    screensaver_title_ = lv_label_create(screensaver_panel_);
    lv_label_set_text(screensaver_title_, "OTRZero");
    lv_obj_set_style_text_font(screensaver_title_, &lv_font_montserrat_16, 0);
    lv_obj_align(screensaver_title_, LV_ALIGN_TOP_MID, 0, 26);

    screensaver_hint_ = lv_label_create(screensaver_panel_);
    lv_label_set_text(screensaver_hint_, "screensaver");
    lv_obj_set_style_text_font(screensaver_hint_, &lv_font_montserrat_10, 0);
    lv_obj_align(screensaver_hint_, LV_ALIGN_TOP_MID, 0, 46);

    for (std::size_t i = 0; i < screensaver_objects_.size(); ++i) {
        screensaver_objects_[i] = lv_obj_create(screensaver_panel_);
        lv_obj_remove_style_all(screensaver_objects_[i]);
        lv_obj_set_style_radius(screensaver_objects_[i], 2, 0);
        lv_obj_set_style_bg_opa(screensaver_objects_[i], LV_OPA_COVER, 0);
        lv_obj_set_size(screensaver_objects_[i], 8, 14);
    }

    radio_tuning_bar_ = lv_bar_create(radio_panel_);
    lv_obj_set_size(radio_tuning_bar_, 172, 10);
    lv_bar_set_range(radio_tuning_bar_, 0, 100);
    lv_bar_set_value(radio_tuning_bar_, 0, LV_ANIM_OFF);
    lv_obj_align(radio_tuning_bar_, LV_ALIGN_BOTTOM_LEFT, 0, -18);

    radio_knob_ = lv_obj_create(radio_panel_);
    lv_obj_set_size(radio_knob_, 48, 48);
    lv_obj_set_style_radius(radio_knob_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(radio_knob_, 2, 0);
    lv_obj_align(radio_knob_, LV_ALIGN_RIGHT_MID, 0, 0);

    radio_knob_label_ = lv_label_create(radio_knob_);
    lv_label_set_text(radio_knob_label_, "TUNE");
    lv_obj_set_style_text_font(radio_knob_label_, &lv_font_montserrat_10, 0);
    lv_obj_center(radio_knob_label_);

    message_ = lv_label_create(root_);
    lv_label_set_text(message_, "Ready.");
    lv_obj_set_style_text_font(message_, &lv_font_montserrat_12, 0);
    lv_obj_align(message_, LV_ALIGN_TOP_LEFT, 8, 143);

    footer_ = lv_label_create(root_);
    lv_label_set_text(footer_, "Tab menu | 8 saver | Bksp delete");
    lv_obj_set_style_text_font(footer_, &lv_font_montserrat_10, 0);
    lv_obj_align(footer_, LV_ALIGN_BOTTOM_LEFT, 8, -1);

    volume_overlay_ = lv_obj_create(root_);
    lv_obj_remove_style_all(volume_overlay_);
    lv_obj_set_size(volume_overlay_, kVolumeOverlayWidth, kVolumeOverlayHeight);
    lv_obj_set_style_radius(volume_overlay_, 6, 0);
    lv_obj_set_style_pad_all(volume_overlay_, 4, 0);
    lv_obj_clear_flag(volume_overlay_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(volume_overlay_, LV_OBJ_FLAG_HIDDEN);

    volume_label_ = lv_label_create(volume_overlay_);
    lv_label_set_text(volume_label_, "Volume 50%");
    lv_obj_set_style_text_font(volume_label_, &lv_font_montserrat_10, 0);
    lv_obj_align(volume_label_, LV_ALIGN_TOP_MID, 0, -1);

    volume_bar_ = lv_bar_create(volume_overlay_);
    lv_obj_set_size(volume_bar_, kVolumeOverlayWidth - 12, 8);
    lv_bar_set_range(volume_bar_, 0, kVolumeMax);
    lv_bar_set_value(volume_bar_, 50, LV_ANIM_OFF);
    lv_obj_align(volume_bar_, LV_ALIGN_BOTTOM_MID, 0, 0);

    for (std::size_t i = 0; i < rows_.size(); ++i) {
        rows_[i].container = lv_obj_create(root_);
        lv_obj_remove_style_all(rows_[i].container);
        lv_obj_set_size(rows_[i].container, kListWidth, kRowHeight);
        lv_obj_set_style_radius(rows_[i].container, 4, 0);
        lv_obj_set_style_border_width(rows_[i].container, 0, 0);
        lv_obj_set_style_pad_left(rows_[i].container, 0, 0);
        lv_obj_set_style_pad_right(rows_[i].container, 0, 0);
        lv_obj_set_style_pad_top(rows_[i].container, 0, 0);
        lv_obj_set_style_pad_bottom(rows_[i].container, 0, 0);
        lv_obj_clear_flag(rows_[i].container, LV_OBJ_FLAG_SCROLLABLE);

        rows_[i].index = lv_label_create(rows_[i].container);
        lv_obj_set_style_text_font(rows_[i].index, &lv_font_montserrat_10, 0);
        lv_obj_align(rows_[i].index, LV_ALIGN_LEFT_MID, 6, 0);

        rows_[i].name = lv_label_create(rows_[i].container);
        lv_label_set_long_mode(rows_[i].name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(rows_[i].name, &lv_font_montserrat_12, 0);
        lv_obj_align(rows_[i].name, LV_ALIGN_LEFT_MID, 36, 0);
    }

    syncSettingsVisibility();
    syncSearchVisibility();
    syncDeleteConfirmVisibility();
    syncViewVisibility();
    syncSettingsLabels();
    syncSearchLabels();
    syncDeleteConfirmLabels();
    syncScreensaverState();
    applyTheme();
    return true;
}

void OtrDeviceScreen::destroy()
{
    if (root_) {
        lv_obj_delete(root_);
    }
    root_ = nullptr;
    header_ = nullptr;
    title_ = nullptr;
    state_ = nullptr;
    settings_button_ = nullptr;
    battery_frame_ = nullptr;
    battery_fill_ = nullptr;
    battery_tip_ = nullptr;
    battery_label_ = nullptr;
    battery_charge_ = nullptr;
    settings_panel_ = nullptr;
    settings_title_ = nullptr;
    settings_view_row_ = nullptr;
    settings_theme_row_ = nullptr;
    settings_screensaver_row_ = nullptr;
    settings_timeout_row_ = nullptr;
    settings_url_row_ = nullptr;
    settings_search_row_ = nullptr;
    settings_view_value_ = nullptr;
    settings_theme_value_ = nullptr;
    settings_screensaver_value_ = nullptr;
    settings_timeout_value_ = nullptr;
    settings_url_label_ = nullptr;
    settings_url_value_ = nullptr;
    settings_url_editor_ = nullptr;
    settings_search_value_ = nullptr;
    settings_status_ = nullptr;
    settings_close_ = nullptr;
    settings_button_label_ = nullptr;
    settings_close_label_ = nullptr;
    radio_knob_label_ = nullptr;
    station_ = nullptr;
    message_ = nullptr;
    footer_ = nullptr;
    volume_overlay_ = nullptr;
    volume_label_ = nullptr;
    volume_bar_ = nullptr;
    radio_panel_ = nullptr;
    radio_station_ = nullptr;
    radio_meta_ = nullptr;
    radio_tuning_bar_ = nullptr;
    radio_knob_ = nullptr;
    radio_hint_ = nullptr;
    screensaver_panel_ = nullptr;
    screensaver_title_ = nullptr;
    screensaver_hint_ = nullptr;
    search_panel_ = nullptr;
    search_title_ = nullptr;
    search_query_row_ = nullptr;
    search_query_label_ = nullptr;
    search_query_value_ = nullptr;
    search_filter_row_ = nullptr;
    search_filter_label_ = nullptr;
    search_filter_value_ = nullptr;
    search_hint_ = nullptr;
    search_status_ = nullptr;
    search_results_panel_ = nullptr;
    search_results_title_ = nullptr;
    search_results_status_ = nullptr;
    delete_panel_ = nullptr;
    delete_title_ = nullptr;
    delete_station_ = nullptr;
    delete_hint_ = nullptr;
    screensaver_objects_ = {};
    rows_ = {};
    search_rows_ = {};
    search_client_.cancel();
    search_mode_ = SearchMode::Closed;
    search_focus_ = SearchFocus::Query;
    search_use_otr_preset_ = true;
    search_loading_ = false;
    search_query_.clear();
    search_status_text_.clear();
    search_results_.clear();
    search_selected_ = 0;
    delete_confirm_visible_ = false;
    delete_target_key_.clear();
    delete_target_name_.clear();
    settings_visible_ = false;
    custom_url_editing_ = false;
    screensaver_mode_ = ScreensaverMode::Wave;
    screensaver_active_ = false;
    custom_url_draft_.clear();
    view_mode_ = ViewMode::List;
    theme_ = ThemePreset::Console;
    screensaver_timeout_ = ScreensaverTimeout::Seconds30;
    settings_focus_ = SettingsItem::View;
    last_activity_ = {};
}

void OtrDeviceScreen::noteActivity()
{
    last_activity_ = std::chrono::steady_clock::now();
    if (screensaver_active_) {
        screensaver_active_ = false;
        syncScreensaverState();
    }
}

void OtrDeviceScreen::toggleScreensaver()
{
    if (screensaver_mode_ == ScreensaverMode::Off) {
        screensaver_active_ = false;
        syncScreensaverState();
        return;
    }

    screensaver_active_ = !screensaver_active_;
    last_activity_ = std::chrono::steady_clock::now();
    syncScreensaverState();
}

void OtrDeviceScreen::setScreensaverEnabled(bool enabled)
{
    screensaver_mode_ = enabled ? (screensaver_mode_ == ScreensaverMode::Off ? ScreensaverMode::Wave : screensaver_mode_)
                                : ScreensaverMode::Off;
    if (screensaver_mode_ == ScreensaverMode::Off) {
        screensaver_active_ = false;
        syncScreensaverState();
    }
    noteActivity();
    syncSettingsLabels();
}

void OtrDeviceScreen::cycleScreensaverMode(int delta)
{
    constexpr int kModeCount = 6;
    int index = static_cast<int>(screensaver_mode_);
    index = (index + delta + kModeCount) % kModeCount;
    screensaver_mode_ = static_cast<ScreensaverMode>(index);

    if (screensaver_mode_ == ScreensaverMode::Off) {
        screensaver_active_ = false;
        syncScreensaverState();
    }

    noteActivity();
    syncSettingsLabels();
    syncSettingsFocus();
}

void OtrDeviceScreen::cycleScreensaverTimeout()
{
    switch (screensaver_timeout_) {
        case ScreensaverTimeout::Off: screensaver_timeout_ = ScreensaverTimeout::Seconds15; break;
        case ScreensaverTimeout::Seconds15: screensaver_timeout_ = ScreensaverTimeout::Seconds30; break;
        case ScreensaverTimeout::Seconds30: screensaver_timeout_ = ScreensaverTimeout::Minutes1; break;
        case ScreensaverTimeout::Minutes1: screensaver_timeout_ = ScreensaverTimeout::Minutes5; break;
        case ScreensaverTimeout::Minutes5: screensaver_timeout_ = ScreensaverTimeout::Off; break;
    }
    noteActivity();
    syncSettingsLabels();
    syncSettingsFocus();
}

void OtrDeviceScreen::toggleSettings()
{
    showSettings(!settings_visible_);
}

void OtrDeviceScreen::showSettings(bool visible)
{
    settings_visible_ = visible;
    if (settings_visible_) {
        settings_focus_ = SettingsItem::View;
        custom_url_editing_ = false;
        custom_url_draft_.clear();
    } else {
        custom_url_editing_ = false;
    }
    syncSettingsVisibility();
    syncCustomUrlEditor();
    syncSettingsLabels();
    syncSettingsFocus();
}

void OtrDeviceScreen::cycleView()
{
    view_mode_ = (view_mode_ == ViewMode::List) ? ViewMode::Radio : ViewMode::List;
    syncViewVisibility();
    syncSettingsLabels();
    syncSettingsFocus();
    applyTheme();
}

void OtrDeviceScreen::cycleTheme()
{
    switch (theme_) {
        case ThemePreset::Console: theme_ = ThemePreset::Classic; break;
        case ThemePreset::Classic: theme_ = ThemePreset::Amber; break;
        case ThemePreset::Amber: theme_ = ThemePreset::Forest; break;
        case ThemePreset::Forest: theme_ = ThemePreset::Indigo; break;
        case ThemePreset::Indigo: theme_ = ThemePreset::Rose; break;
        case ThemePreset::Rose: theme_ = ThemePreset::Console; break;
    }
    syncSettingsLabels();
    syncSettingsFocus();
    applyTheme();
}

bool OtrDeviceScreen::handleSettingsKey(std::uint32_t key, PlaybackModel& playback)
{
    if (!settings_visible_) {
        return false;
    }

    if (custom_url_editing_) {
        if (key == device_key::Escape || key == device_key::Menu) {
            custom_url_editing_ = false;
            custom_url_draft_.clear();
            syncCustomUrlEditor();
            syncSettingsLabels();
            syncSettingsFocus();
            return true;
        }
        if (key == device_key::Enter) {
            if (!custom_url_draft_.empty()) {
                playback.addCustomStation(custom_url_draft_);
            }
            custom_url_editing_ = false;
            custom_url_draft_.clear();
            syncCustomUrlEditor();
            syncSettingsLabels();
            syncSettingsFocus();
            return true;
        }
        if (key == device_key::Backspace) {
            if (!custom_url_draft_.empty()) {
                custom_url_draft_.pop_back();
                syncCustomUrlEditor();
            }
            return true;
        }
        if (key >= 32 && key <= 126) {
            if (custom_url_draft_.size() < 255) {
                custom_url_draft_.push_back(static_cast<char>(key));
                syncCustomUrlEditor();
            }
            return true;
        }
        return true;
    }

    auto moveFocus = [this](int delta) {
        int index = static_cast<int>(settings_focus_);
        const int count = 7;
        index = (index + delta + count) % count;
        settings_focus_ = static_cast<SettingsItem>(index);
    };

    if (key == device_key::Menu || key == device_key::Escape) {
        showSettings(false);
        return true;
    }
    if (key == device_key::Up) {
        moveFocus(-1);
        syncSettingsLabels();
        syncSettingsFocus();
        return true;
    }
    if (key == device_key::Down) {
        moveFocus(1);
        syncSettingsLabels();
        syncSettingsFocus();
        return true;
    }
    if (key == device_key::Left || key == device_key::Right || key == device_key::Enter) {
        switch (settings_focus_) {
            case SettingsItem::View:
                cycleView();
                return true;
            case SettingsItem::Theme:
                cycleTheme();
                return true;
            case SettingsItem::Screensaver:
                cycleScreensaverMode(key == device_key::Left ? -1 : 1);
                return true;
            case SettingsItem::Timeout:
                cycleScreensaverTimeout();
                return true;
            case SettingsItem::Url:
                if (key == device_key::Enter) {
                    custom_url_editing_ = true;
                    custom_url_draft_.clear();
                    syncCustomUrlEditor();
                    syncSettingsLabels();
                    syncSettingsFocus();
                }
                return true;
            case SettingsItem::Search:
                if (key == device_key::Enter) {
                    openSearch();
                }
                return true;
            case SettingsItem::Back:
                showSettings(false);
                return true;
        }
    }

    return true;
}

void OtrDeviceScreen::syncSettingsVisibility()
{
    if (!settings_panel_) {
        return;
    }
    if (settings_visible_ && !searchVisible()) {
        lv_obj_clear_flag(settings_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(settings_panel_);
        lv_obj_align(settings_panel_, LV_ALIGN_CENTER, 0, 0);
    } else {
        lv_obj_add_flag(settings_panel_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::syncViewVisibility()
{
    const bool radio_view = view_mode_ == ViewMode::Radio;

    if (station_) {
        if (radio_view) {
            lv_obj_add_flag(station_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(station_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(station_, LV_ALIGN_TOP_LEFT, 8, 31);
        }
    }

    if (radio_panel_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(radio_panel_, LV_ALIGN_CENTER, 0, 12);
        } else {
            lv_obj_add_flag(radio_panel_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_station_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_station_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_station_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_meta_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_meta_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_meta_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_tuning_bar_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_tuning_bar_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_tuning_bar_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_knob_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_knob_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_knob_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_hint_) {
        if (radio_view) {
            lv_obj_clear_flag(radio_hint_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(radio_hint_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    for (const auto& row : rows_) {
        if (!row.container) {
            continue;
        }
        if (radio_view) {
            lv_obj_add_flag(row.container, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(row.container, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void OtrDeviceScreen::syncSettingsLabels()
{
    if (settings_view_value_) {
        lv_label_set_text(settings_view_value_, viewName(view_mode_));
    }
    if (settings_theme_value_) {
        lv_label_set_text(settings_theme_value_, themeName(theme_));
    }
    if (settings_screensaver_value_) {
        lv_label_set_text(settings_screensaver_value_, screensaverModeName(screensaver_mode_));
    }
    if (settings_timeout_value_) {
        lv_label_set_text(settings_timeout_value_, timeoutName(screensaver_timeout_));
    }
    if (settings_url_value_) {
        lv_label_set_text(settings_url_value_, custom_url_editing_ ? "Typing URL…" : "Press Enter to add");
    }
    if (settings_status_) {
        const char* status = nullptr;
        if (custom_url_editing_) {
            status = "Editing URL. Enter saves. Esc cancels.";
        } else {
            switch (settings_focus_) {
                case SettingsItem::View:
                    status = "View selected. Enter or Left/Right changes it.";
                    break;
                case SettingsItem::Theme:
                    status = "Theme selected. Enter or Left/Right cycles it.";
                    break;
                case SettingsItem::Screensaver:
                    status = screensaver_mode_ == ScreensaverMode::Off
                                 ? "Saver is off. Enter or Left/Right picks a mode."
                                 : "Saver selected. Enter or Left/Right changes it.";
                    break;
                case SettingsItem::Timeout:
                    status = "Timeout selected. Enter cycles it.";
                    break;
                case SettingsItem::Url:
                    status = "URL selected. Enter opens the editor.";
                    break;
                case SettingsItem::Search:
                    status = "Search selected. Enter opens station search.";
                    break;
                case SettingsItem::Back:
                    status = "Back selected. Enter closes settings.";
                    break;
            }
        }
        lv_label_set_text(settings_status_, status);
    }
    syncCustomUrlEditor();
}

void OtrDeviceScreen::syncSettingsFocus()
{
    if (!settings_panel_) {
        return;
    }

    const ThemeColors theme = themeInfo(theme_).colors;
    auto styleRow = [&](lv_obj_t* row, bool selected) {
        if (!row) {
            return;
        }
        lv_obj_set_style_bg_color(row, colorFromHex(selected ? theme.row_active : theme.panel), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row, colorFromHex(selected ? theme.accent : theme.panel_border), 0);
        lv_obj_set_style_border_width(row, selected ? 1 : 0, 0);
    };

    styleRow(settings_view_row_, settings_focus_ == SettingsItem::View);
    styleRow(settings_theme_row_, settings_focus_ == SettingsItem::Theme);
    styleRow(settings_screensaver_row_, settings_focus_ == SettingsItem::Screensaver);
    styleRow(settings_timeout_row_, settings_focus_ == SettingsItem::Timeout);
    styleRow(settings_url_row_, settings_focus_ == SettingsItem::Url || custom_url_editing_);
    styleRow(settings_search_row_, settings_focus_ == SettingsItem::Search);

    if (settings_close_) {
        const bool selected = settings_focus_ == SettingsItem::Back;
        lv_obj_set_style_bg_color(settings_close_, colorFromHex(selected ? theme.row_active : theme.header), 0);
        lv_obj_set_style_bg_opa(settings_close_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(settings_close_, colorFromHex(selected ? theme.accent : theme.panel_border), 0);
        lv_obj_set_style_border_width(settings_close_, selected ? 1 : 0, 0);
    }

    if (settings_url_editor_) {
        lv_obj_set_style_border_color(settings_url_editor_, colorFromHex(custom_url_editing_ ? theme.accent : theme.panel_border), 0);
    }
}

void OtrDeviceScreen::syncScreensaverState()
{
    if (!screensaver_panel_) {
        return;
    }

    if (screensaver_active_) {
        lv_obj_clear_flag(screensaver_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(screensaver_panel_);
        lv_obj_set_style_bg_color(screensaver_panel_, lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(screensaver_panel_, LV_OPA_COVER, 0);
    } else {
        lv_obj_add_flag(screensaver_panel_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::updateScreensaverEffect()
{
    if (!screensaver_active_ || !screensaver_panel_) {
        return;
    }

    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    const float seconds = static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count()) / 1000.0f;
    const ThemeColors theme = themeInfo(theme_).colors;

    if (screensaver_title_) {
        lv_label_set_text(screensaver_title_, "OTRZero");
    }
    if (screensaver_hint_) {
        lv_label_set_text(screensaver_hint_, screensaverModeName(screensaver_mode_));
    }

    auto setObject = [](lv_obj_t* obj, int x, int y, int w, int h, std::uint32_t color, bool round = true) {
        if (!obj) {
            return;
        }
        lv_obj_set_pos(obj, x, y);
        lv_obj_set_size(obj, w, h);
        lv_obj_set_style_radius(obj, round ? LV_RADIUS_CIRCLE : 2, 0);
        lv_obj_set_style_bg_color(obj, colorFromHex(color), 0);
        lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    };

    switch (screensaver_mode_) {
        case ScreensaverMode::Off:
            break;
        case ScreensaverMode::Wave: {
            const int mid_y = 88;
            const int base_x = 46;
            const int spacing = 25;
            for (std::size_t i = 0; i < screensaver_objects_.size(); ++i) {
                const float wave = std::sin(seconds * 3.2f + static_cast<float>(i) * 0.7f);
                const int height = 8 + static_cast<int>((wave + 1.0f) * 15.0f);
                const int x = base_x + static_cast<int>(i) * spacing;
                const int y = mid_y + (18 - height);
                setObject(screensaver_objects_[i], x, y, 10, height, i % 2 == 0 ? theme.accent : theme.text, false);
            }
            break;
        }
        case ScreensaverMode::Matrix: {
            const int top = 8;
            const int area_height = 130;
            const int base_x = 22;
            const int spacing = 34;
            for (std::size_t i = 0; i < screensaver_objects_.size(); ++i) {
                const float speed = 0.9f + static_cast<float>(i) * 0.08f;
                const float phase = seconds * speed + static_cast<float>(i) * 0.22f;
                const float wrapped = std::fmod(phase, 1.0f);
                const int trail = 8 + static_cast<int>((1.0f - wrapped) * 18.0f);
                const int y = top + static_cast<int>(wrapped * static_cast<float>(area_height));
                const int x = base_x + static_cast<int>(i) * spacing;
                setObject(screensaver_objects_[i], x, y, 5, trail, i % 3 == 0 ? theme.text : theme.accent, false);
            }
            break;
        }
        case ScreensaverMode::Orbit: {
            const int cx = 160;
            const int cy = 88;
            for (std::size_t i = 0; i < screensaver_objects_.size(); ++i) {
                const float radius = 18.0f + static_cast<float>(i % 4) * 10.0f;
                const float angle = seconds * (0.9f + static_cast<float>(i) * 0.06f) + static_cast<float>(i) * 0.9f;
                const int x = cx + static_cast<int>(std::cos(angle) * radius);
                const int y = cy + static_cast<int>(std::sin(angle * 1.3f) * (radius * 0.65f));
                const int size = 5 + static_cast<int>(i % 3) * 2;
                setObject(screensaver_objects_[i], x, y, size, size, i % 2 == 0 ? theme.accent : theme.text, true);
            }
            break;
        }
        case ScreensaverMode::Bounce: {
            auto triangle = [](float value) {
                float wrapped = std::fmod(value, 2.0f);
                if (wrapped < 0.0f) {
                    wrapped += 2.0f;
                }
                return wrapped < 1.0f ? wrapped : 2.0f - wrapped;
            };

            const int left = 20;
            const int top = 34;
            const int width = 280;
            const int height = 100;
            for (std::size_t i = 0; i < screensaver_objects_.size(); ++i) {
                const float sx = triangle(seconds * (0.55f + static_cast<float>(i) * 0.05f) + static_cast<float>(i) * 0.31f);
                const float sy = triangle(seconds * (0.72f + static_cast<float>(i) * 0.04f) + static_cast<float>(i) * 0.47f);
                const int size = 6 + static_cast<int>(i % 4) * 2;
                const int x = left + static_cast<int>(sx * static_cast<float>(width - size));
                const int y = top + static_cast<int>(sy * static_cast<float>(height - size));
                setObject(screensaver_objects_[i], x, y, size, size, i % 2 == 0 ? theme.text : theme.accent, true);
            }
            break;
        }
        case ScreensaverMode::RetroGeometry: {
            auto triangle = [](float value) {
                float wrapped = std::fmod(value, 2.0f);
                if (wrapped < 0.0f) {
                    wrapped += 2.0f;
                }
                return wrapped < 1.0f ? wrapped : 2.0f - wrapped;
            };

            const int cx = 160;
            const int cy = 88;
            const float pulse = 0.5f + 0.5f * std::sin(seconds * 2.4f);

            // Orbiting geometric shapes
            for (std::size_t i = 0; i < 4 && i < screensaver_objects_.size(); ++i) {
                const float radius = 20.0f + static_cast<float>(i) * 11.0f;
                const float angle = seconds * (0.7f + static_cast<float>(i) * 0.12f) + static_cast<float>(i) * 1.4f;
                const int x = cx + static_cast<int>(std::cos(angle) * radius);
                const int y = cy + static_cast<int>(std::sin(angle * 1.2f) * radius * 0.7f);
                const int size = 8 + static_cast<int>(pulse * 8.0f) + static_cast<int>(i % 2) * 3;
                setObject(screensaver_objects_[i], x, y, size, size, i % 2 == 0 ? theme.accent : theme.text, i % 2 == 0);
            }

            // Horizontal/vertical scan lines
            if (screensaver_objects_.size() > 4) {
                const int y = 24 + static_cast<int>(triangle(seconds * 0.6f + 0.15f) * 112.0f);
                setObject(screensaver_objects_[4], 22, y, 276, 2, theme.subdued, false);
            }
            if (screensaver_objects_.size() > 5) {
                const int x = 28 + static_cast<int>(triangle(seconds * 0.45f + 0.6f) * 264.0f);
                setObject(screensaver_objects_[5], x, 36, 2, 94, theme.accent, false);
            }

            // Pulsing geometry in the corners
            if (screensaver_objects_.size() > 6) {
                const int size = 10 + static_cast<int>(pulse * 10.0f);
                setObject(screensaver_objects_[6], 38, 124 - static_cast<int>(pulse * 16.0f), size, size,
                          theme.text, false);
            }
            if (screensaver_objects_.size() > 7) {
                const int size = 8 + static_cast<int>((1.0f - pulse) * 12.0f);
                setObject(screensaver_objects_[7], 272 - size, 44 + static_cast<int>(pulse * 22.0f), size, size,
                          theme.accent, true);
            }
            break;
        }
    }
}

void OtrDeviceScreen::syncBatteryState(const BatterySnapshot& battery)
{
    auto setHidden = [](lv_obj_t* obj, bool hidden) {
        if (!obj) {
            return;
        }
        if (hidden) {
            lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
        }
    };

    const ThemeColors theme = themeInfo(theme_).colors;
    const bool visible = battery.available;

    setHidden(battery_frame_, !visible);
    setHidden(battery_fill_, !visible);
    setHidden(battery_tip_, !visible);
    setHidden(battery_label_, !visible);
    setHidden(battery_charge_, !visible || !battery.charging);

    if (!visible) {
        return;
    }

    const int percent = battery.percent >= 0 ? std::clamp(battery.percent, 0, 100) : -1;
    const int inner_width = 18;
    const int fill_width = percent < 0 ? 6 : std::max(2, (percent * inner_width) / 100);

    if (battery_fill_) {
        lv_obj_set_pos(battery_fill_, 1, 1);
        lv_obj_set_size(battery_fill_, fill_width, 8);
    }

    std::uint32_t fill_color = theme.accent;
    if (battery.charging) {
        fill_color = 0x7ed48a;
    } else if (percent >= 0 && percent < 20) {
        fill_color = 0xd06a5d;
    } else if (percent >= 0 && percent < 50) {
        fill_color = 0xd8a24a;
    }

    if (battery_frame_) {
        lv_obj_set_style_bg_color(battery_frame_, colorFromHex(theme.header), 0);
        lv_obj_set_style_bg_opa(battery_frame_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(battery_frame_, colorFromHex(theme.panel_border), 0);
    }
    if (battery_fill_) {
        lv_obj_set_style_bg_color(battery_fill_, colorFromHex(fill_color), 0);
        lv_obj_set_style_bg_opa(battery_fill_, LV_OPA_COVER, 0);
    }
    if (battery_tip_) {
        lv_obj_set_style_bg_color(battery_tip_, colorFromHex(theme.panel_border), 0);
        lv_obj_set_style_bg_opa(battery_tip_, LV_OPA_COVER, 0);
    }
    if (battery_label_) {
        const std::string text = percent >= 0 ? (std::to_string(percent) + "%") : std::string("--");
        lv_label_set_text(battery_label_, text.c_str());
        lv_obj_set_style_text_color(battery_label_, colorFromHex(theme.text), 0);
    }
    if (battery_charge_) {
        lv_label_set_text(battery_charge_, battery.charging ? "+" : "");
        lv_obj_set_style_text_color(battery_charge_, colorFromHex(fill_color), 0);
    }
}

void OtrDeviceScreen::syncCustomUrlEditor()
{
    if (!settings_url_editor_ || !settings_url_value_) {
        return;
    }

    if (custom_url_editing_) {
        lv_obj_clear_flag(settings_url_editor_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(settings_url_value_, LV_OBJ_FLAG_HIDDEN);
        lv_textarea_set_text(settings_url_editor_, custom_url_draft_.c_str());
        lv_textarea_set_cursor_pos(settings_url_editor_, LV_TEXTAREA_CURSOR_LAST);
    } else {
        lv_obj_add_flag(settings_url_editor_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(settings_url_value_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::openSearch()
{
    search_client_.cancel();
    search_mode_ = SearchMode::Input;
    search_focus_ = SearchFocus::Query;
    search_use_otr_preset_ = true;
    search_loading_ = false;
    search_query_.clear();
    search_status_text_.clear();
    search_results_.clear();
    search_selected_ = 0;
    syncSearchVisibility();
    syncSearchLabels();
    syncSearchFocus();
    applyTheme();
}

void OtrDeviceScreen::closeSearch(bool return_to_settings)
{
    search_client_.cancel();
    search_loading_ = false;
    search_mode_ = SearchMode::Closed;
    search_focus_ = SearchFocus::Query;
    settings_visible_ = return_to_settings;
    syncSearchVisibility();
    syncSettingsVisibility();
    syncSearchLabels();
    syncSettingsLabels();
}

void OtrDeviceScreen::submitSearch()
{
    StationSearchQuery query = search_use_otr_preset_
                                   ? otrPresetSearchQuery(search_query_)
                                   : StationSearchQuery{};
    if (!search_use_otr_preset_) {
        query.name = search_query_;
    }
    query.limit = 30;

    search_client_.startSearch(std::move(query));
    search_mode_ = SearchMode::Results;
    search_loading_ = true;
    search_status_text_.clear();
    search_results_.clear();
    search_selected_ = 0;
    syncSearchVisibility();
    syncSearchLabels();
    syncSearchFocus();
}

void OtrDeviceScreen::pollSearch(const PlaybackModel& playback)
{
    if (search_mode_ != SearchMode::Results || !search_loading_) {
        return;
    }

    std::optional<StationSearchResult> result = search_client_.takeResult();
    if (!result) {
        return;
    }

    search_loading_ = false;
    if (result->cancelled) {
        search_status_text_ = "Search cancelled.";
        return;
    }
    if (!result->success) {
        search_status_text_ = result->error.empty() ? "Search failed." : result->error;
        return;
    }

    search_results_ = std::move(result->stations);
    for (Station& station : search_results_) {
        station.is_favorite = playback.isFavorite(station);
    }
    search_selected_ = 0;
    search_status_text_.clear();
}

void OtrDeviceScreen::syncSearchVisibility()
{
    if (search_panel_) {
        if (search_mode_ == SearchMode::Input) {
            lv_obj_clear_flag(search_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(search_panel_);
            lv_obj_align(search_panel_, LV_ALIGN_CENTER, 0, 0);
        } else {
            lv_obj_add_flag(search_panel_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (search_results_panel_) {
        if (search_mode_ == SearchMode::Results) {
            lv_obj_clear_flag(search_results_panel_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(search_results_panel_);
            lv_obj_align(search_results_panel_, LV_ALIGN_CENTER, 0, 0);
        } else {
            lv_obj_add_flag(search_results_panel_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    syncSettingsVisibility();
}

void OtrDeviceScreen::syncSearchLabels()
{
    if (search_query_value_) {
        const std::string text = search_query_.empty() ? std::string("Type a station name") : search_query_;
        lv_label_set_text(search_query_value_, text.c_str());
    }
    if (search_filter_value_) {
        lv_label_set_text(search_filter_value_, search_use_otr_preset_ ? "OTR tag" : "All stations");
    }
    if (search_status_) {
        const char* status = search_status_text_.empty()
                                 ? "Enter: search   Left/Right: filter"
                                 : search_status_text_.c_str();
        lv_label_set_text(search_status_, status);
    }
    if (search_results_title_) {
        if (search_loading_) {
            lv_label_set_text(search_results_title_, "Searching...");
        } else {
            const std::string title = "Search Results (" + std::to_string(search_results_.size()) + ")";
            lv_label_set_text(search_results_title_, title.c_str());
        }
    }
    if (search_results_status_) {
        if (search_loading_) {
            lv_label_set_text(search_results_status_, "Searching...   Esc: cancel");
        } else if (!search_status_text_.empty()) {
            lv_label_set_text(search_results_status_, search_status_text_.c_str());
        } else if (search_results_.empty()) {
            lv_label_set_text(search_results_status_, "No stations found. Esc: back");
        } else {
            lv_label_set_text(search_results_status_, "Enter: play   A: favorite   Esc: back");
        }
    }
}

void OtrDeviceScreen::syncSearchFocus()
{
    if (!search_panel_) {
        return;
    }

    const ThemeColors theme = themeInfo(theme_).colors;
    auto styleRow = [&](lv_obj_t* row, bool selected) {
        if (!row) {
            return;
        }
        lv_obj_set_style_bg_color(row, colorFromHex(selected ? theme.row_active : theme.row), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row, colorFromHex(selected ? theme.accent : theme.panel_border), 0);
        lv_obj_set_style_border_width(row, selected ? 1 : 0, 0);
    };

    styleRow(search_query_row_, search_mode_ == SearchMode::Input && search_focus_ == SearchFocus::Query);
    styleRow(search_filter_row_, search_mode_ == SearchMode::Input && search_focus_ == SearchFocus::Filter);
}

bool OtrDeviceScreen::handleSearchKey(std::uint32_t key, PlaybackModel& playback)
{
    if (search_mode_ == SearchMode::Closed) {
        return false;
    }

    if (search_mode_ == SearchMode::Input) {
        if (key == device_key::Escape || key == device_key::Menu) {
            closeSearch(true);
            return true;
        }
        if (key == device_key::Up || key == device_key::Down) {
            search_focus_ = search_focus_ == SearchFocus::Query ? SearchFocus::Filter : SearchFocus::Query;
            syncSearchLabels();
            syncSearchFocus();
            return true;
        }
        if (search_focus_ == SearchFocus::Filter) {
            if (key == device_key::Left || key == device_key::Right || key == device_key::Enter) {
                search_use_otr_preset_ = !search_use_otr_preset_;
                search_status_text_.clear();
                syncSearchLabels();
                syncSearchFocus();
            }
            return true;
        }

        if (key == device_key::Enter) {
            submitSearch();
            return true;
        }
        if (key == device_key::Backspace) {
            if (!search_query_.empty()) {
                search_query_.pop_back();
                search_status_text_.clear();
                syncSearchLabels();
            }
            return true;
        }
        if (key >= 32 && key <= 126) {
            if (search_query_.size() < kSearchMaxQueryLength) {
                search_query_.push_back(static_cast<char>(key));
                search_status_text_.clear();
                syncSearchLabels();
            }
            return true;
        }
        return true;
    }

    if (search_loading_) {
        if (key == device_key::Escape || key == device_key::Menu) {
            search_client_.cancel();
            search_loading_ = false;
            search_mode_ = SearchMode::Input;
            search_focus_ = SearchFocus::Query;
            search_status_text_ = "Search cancelled.";
            syncSearchVisibility();
            syncSearchLabels();
            syncSearchFocus();
        }
        return true;
    }

    if (key == device_key::Escape || key == device_key::Menu) {
        search_mode_ = SearchMode::Input;
        search_focus_ = SearchFocus::Query;
        search_status_text_.clear();
        syncSearchVisibility();
        syncSearchLabels();
        syncSearchFocus();
        return true;
    }

    if (search_results_.empty()) {
        return true;
    }

    if (key == device_key::Up || key == device_key::Left) {
        const std::size_t count = search_results_.size();
        search_selected_ = (search_selected_ + count - 1) % count;
        syncSearchLabels();
        return true;
    }
    if (key == device_key::Down || key == device_key::Right) {
        search_selected_ = (search_selected_ + 1) % search_results_.size();
        syncSearchLabels();
        return true;
    }
    if (key == device_key::Enter) {
        Station station = search_results_[search_selected_];
        station.is_favorite = playback.isFavorite(station);
        playback.addStation(station);
        if (!playback.snapshot().playing) {
            playback.togglePlayback();
        }
        closeSearch(false);
        return true;
    }
    if (key == 'a' || key == 'A' || key == '5' || key == device_key::Key5) {
        Station& station = search_results_[search_selected_];
        playback.toggleFavorite(station);
        station.is_favorite = playback.isFavorite(station);
        search_status_text_ = station.is_favorite ? "Added to Favorites" : "Removed from Favorites";
        syncSearchLabels();
        syncSearchFocus();
        return true;
    }
    return true;
}

void OtrDeviceScreen::renderSearch()
{
    if (!search_panel_ || !search_results_panel_) {
        return;
    }

    syncSearchVisibility();
    syncSearchLabels();
    syncSearchFocus();

    if (search_mode_ != SearchMode::Results) {
        return;
    }

    const ThemeColors theme = themeInfo(theme_).colors;
    const std::size_t count = search_results_.size();
    const std::size_t window_size = std::min(kSearchVisibleRows, count);
    std::size_t start = 0;
    if (count > window_size && search_selected_ >= window_size / 2) {
        start = search_selected_ - window_size / 2;
        if (start + window_size > count) {
            start = count - window_size;
        }
    }

    for (std::size_t row = 0; row < search_rows_.size(); ++row) {
        Row& row_widgets = search_rows_[row];
        if (!row_widgets.container) {
            continue;
        }
        const std::size_t index = start + row;
        const bool visible = row < window_size && index < count;
        if (!visible) {
            lv_obj_add_flag(row_widgets.container, LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        lv_obj_clear_flag(row_widgets.container, LV_OBJ_FLAG_HIDDEN);
        const Station& station = search_results_[index];
        std::string index_text = std::to_string(index + 1);
        if (index_text.size() < 2) {
            index_text.insert(index_text.begin(), '0');
        }
        const std::string name_text = (station.is_favorite ? "* " : "") + station.name;
        lv_label_set_text(row_widgets.index, index_text.c_str());
        lv_label_set_text(row_widgets.name, name_text.c_str());
        lv_obj_align(row_widgets.container, LV_ALIGN_TOP_LEFT, 0,
                     16 + static_cast<int>(row) * (kSearchRowHeight + kSearchRowGap));
        lv_obj_set_style_bg_color(row_widgets.container,
                                  colorFromHex(index == search_selected_ ? theme.row_active : theme.row), 0);
        lv_obj_set_style_bg_opa(row_widgets.container, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(row_widgets.container, index == search_selected_ ? 1 : 0, 0);
        lv_obj_set_style_border_color(row_widgets.container, colorFromHex(theme.accent), 0);
        lv_obj_set_style_text_color(row_widgets.index, colorFromHex(theme.subdued), 0);
        lv_obj_set_style_text_color(row_widgets.name,
                                    colorFromHex(index == search_selected_ ? theme.text : theme.subdued), 0);
    }
}

void OtrDeviceScreen::requestDelete(const PlaybackModel& playback)
{
    if (playback.snapshot().state != PlaybackState::Stopped) {
        return;
    }
    const std::vector<Station> stations = playback.stations();
    if (stations.empty()) {
        return;
    }
    const std::size_t index = std::min(playback.snapshot().selected_index, stations.size() - 1);
    delete_target_key_ = stationKey(stations[index]);
    delete_target_name_ = stations[index].name;
    delete_confirm_visible_ = true;
    syncDeleteConfirmVisibility();
    syncDeleteConfirmLabels();
}

bool OtrDeviceScreen::handleDeleteConfirmKey(std::uint32_t key, PlaybackModel& playback)
{
    if (!delete_confirm_visible_) {
        return false;
    }

    if (key == 'y' || key == 'Y') {
        if (!delete_target_key_.empty()) {
            playback.removeStation(delete_target_key_);
        }
        closeDeleteConfirm();
        return true;
    }
    if (key == 'n' || key == 'N' || key == device_key::Escape || key == device_key::Menu) {
        closeDeleteConfirm();
        return true;
    }
    return true;
}

void OtrDeviceScreen::closeDeleteConfirm()
{
    delete_confirm_visible_ = false;
    delete_target_key_.clear();
    delete_target_name_.clear();
    syncDeleteConfirmVisibility();
    syncDeleteConfirmLabels();
}

void OtrDeviceScreen::syncDeleteConfirmVisibility()
{
    if (!delete_panel_) {
        return;
    }
    if (delete_confirm_visible_) {
        lv_obj_clear_flag(delete_panel_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(delete_panel_);
        lv_obj_align(delete_panel_, LV_ALIGN_CENTER, 0, 0);
    } else {
        lv_obj_add_flag(delete_panel_, LV_OBJ_FLAG_HIDDEN);
    }
}

void OtrDeviceScreen::syncDeleteConfirmLabels()
{
    if (delete_station_) {
        lv_label_set_text(delete_station_, delete_target_name_.empty() ? "Station" : delete_target_name_.c_str());
    }
}

void OtrDeviceScreen::applyTheme()
{
    if (!root_) {
        return;
    }

    const ThemeColors theme = themeInfo(theme_).colors;
    const bool radio_view = view_mode_ == ViewMode::Radio;

    lv_obj_set_style_bg_color(root_, colorFromHex(theme.background), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);

    lv_obj_set_style_bg_color(header_, colorFromHex(theme.header), 0);
    lv_obj_set_style_bg_opa(header_, LV_OPA_COVER, 0);

    lv_obj_set_style_text_color(title_, colorFromHex(theme.text), 0);
    lv_obj_set_style_text_color(state_, colorFromHex(theme.text), 0);
    lv_obj_set_style_text_color(station_, colorFromHex(theme.accent), 0);
    lv_obj_set_style_text_color(message_, colorFromHex(theme.subdued), 0);
    lv_obj_set_style_text_color(footer_, colorFromHex(theme.subdued), 0);
    if (screensaver_panel_) {
        lv_obj_set_style_bg_color(screensaver_panel_, lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(screensaver_panel_, LV_OPA_COVER, 0);
    }
    if (screensaver_title_) {
        lv_obj_set_style_text_color(screensaver_title_, colorFromHex(theme.text), 0);
    }
    if (screensaver_hint_) {
        lv_obj_set_style_text_color(screensaver_hint_, colorFromHex(theme.subdued), 0);
    }

    lv_obj_set_style_bg_color(settings_button_, colorFromHex(theme.panel), 0);
    lv_obj_set_style_border_color(settings_button_, colorFromHex(theme.accent), 0);
    lv_obj_set_style_bg_opa(settings_button_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(settings_button_, colorFromHex(theme.text), 0);

    lv_obj_set_style_bg_color(settings_panel_, colorFromHex(theme.panel), 0);
    lv_obj_set_style_bg_opa(settings_panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(settings_panel_, colorFromHex(theme.panel_border), 0);
    lv_obj_set_style_text_color(settings_title_, colorFromHex(theme.text), 0);
    if (settings_view_row_) {
        lv_obj_set_style_border_color(settings_view_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_theme_row_) {
        lv_obj_set_style_border_color(settings_theme_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_screensaver_row_) {
        lv_obj_set_style_border_color(settings_screensaver_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_timeout_row_) {
        lv_obj_set_style_border_color(settings_timeout_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_url_row_) {
        lv_obj_set_style_border_color(settings_url_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_search_row_) {
        lv_obj_set_style_border_color(settings_search_row_, colorFromHex(theme.panel_border), 0);
    }
    if (settings_search_value_) {
        lv_obj_set_style_text_color(settings_search_value_, colorFromHex(theme.text), 0);
    }
    if (settings_view_value_) {
        lv_obj_set_style_text_color(settings_view_value_, colorFromHex(theme.text), 0);
    }
    if (settings_theme_value_) {
        lv_obj_set_style_text_color(settings_theme_value_, colorFromHex(theme.text), 0);
    }
    if (settings_screensaver_value_) {
        lv_obj_set_style_text_color(settings_screensaver_value_, colorFromHex(theme.text), 0);
    }
    if (settings_timeout_value_) {
        lv_obj_set_style_text_color(settings_timeout_value_, colorFromHex(theme.text), 0);
    }
    if (settings_url_label_) {
        lv_obj_set_style_text_color(settings_url_label_, colorFromHex(theme.subdued), 0);
    }
    if (settings_url_value_) {
        lv_obj_set_style_text_color(settings_url_value_, colorFromHex(theme.text), 0);
    }
    if (settings_status_) {
        lv_obj_set_style_text_color(settings_status_, colorFromHex(theme.subdued), 0);
    }
    if (settings_url_editor_) {
        lv_obj_set_style_bg_color(settings_url_editor_, colorFromHex(theme.overlay), 0);
        lv_obj_set_style_bg_opa(settings_url_editor_, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(settings_url_editor_, colorFromHex(theme.text), 0);
    }
    if (settings_button_label_) {
        lv_obj_set_style_text_color(settings_button_label_, colorFromHex(theme.text), 0);
    }
    if (settings_close_label_) {
        lv_obj_set_style_text_color(settings_close_label_, colorFromHex(theme.text), 0);
    }
    if (battery_frame_) {
        lv_obj_set_style_bg_color(battery_frame_, colorFromHex(theme.header), 0);
        lv_obj_set_style_bg_opa(battery_frame_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(battery_frame_, colorFromHex(theme.panel_border), 0);
    }
    if (battery_fill_) {
        lv_obj_set_style_bg_color(battery_fill_, colorFromHex(theme.accent), 0);
        lv_obj_set_style_bg_opa(battery_fill_, LV_OPA_COVER, 0);
    }
    if (battery_tip_) {
        lv_obj_set_style_bg_color(battery_tip_, colorFromHex(theme.panel_border), 0);
        lv_obj_set_style_bg_opa(battery_tip_, LV_OPA_COVER, 0);
    }
    if (battery_label_) {
        lv_obj_set_style_text_color(battery_label_, colorFromHex(theme.text), 0);
    }
    if (battery_charge_) {
        lv_obj_set_style_text_color(battery_charge_, colorFromHex(theme.accent), 0);
    }

    lv_obj_set_style_bg_color(settings_close_, colorFromHex(theme.header), 0);
    lv_obj_set_style_bg_opa(settings_close_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(settings_close_, colorFromHex(theme.text), 0);
    lv_obj_set_style_border_color(settings_close_, colorFromHex(theme.panel_border), 0);

    lv_obj_set_style_text_color(station_, colorFromHex(radio_view ? theme.text : theme.accent), 0);
    if (radio_station_) {
        lv_obj_set_style_text_color(radio_station_, colorFromHex(theme.text), 0);
    }
    if (radio_meta_) {
        lv_obj_set_style_text_color(radio_meta_, colorFromHex(theme.subdued), 0);
    }
    if (radio_hint_) {
        lv_obj_set_style_text_color(radio_hint_, colorFromHex(theme.subdued), 0);
    }

    lv_obj_set_style_bg_color(volume_overlay_, colorFromHex(theme.overlay), 0);
    lv_obj_set_style_bg_opa(volume_overlay_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(volume_label_, colorFromHex(theme.text), 0);
    lv_obj_set_style_bg_color(volume_bar_, colorFromHex(theme.bar_main), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(volume_bar_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(volume_bar_, colorFromHex(theme.bar_indicator), LV_PART_INDICATOR);

    if (radio_panel_) {
        lv_obj_set_style_bg_color(radio_panel_, colorFromHex(theme.panel), 0);
        lv_obj_set_style_bg_opa(radio_panel_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(radio_panel_, colorFromHex(theme.panel_border), 0);
    }
    if (radio_knob_) {
        lv_obj_set_style_bg_color(radio_knob_, colorFromHex(theme.dial), 0);
        lv_obj_set_style_bg_opa(radio_knob_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(radio_knob_, colorFromHex(theme.knob), 0);
    }
    if (radio_knob_label_) {
        lv_obj_set_style_text_color(radio_knob_label_, colorFromHex(theme.text), 0);
    }
    if (radio_tuning_bar_) {
        lv_obj_set_style_bg_color(radio_tuning_bar_, colorFromHex(theme.row), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(radio_tuning_bar_, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(radio_tuning_bar_, colorFromHex(theme.bar_indicator), LV_PART_INDICATOR);
    }

    for (const auto& row : rows_) {
        if (!row.container) {
            continue;
        }
        lv_obj_set_style_bg_color(row.container, colorFromHex(theme.row), 0);
        lv_obj_set_style_bg_opa(row.container, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row.container, colorFromHex(theme.accent), 0);
        lv_obj_set_style_text_color(row.index, colorFromHex(theme.subdued), 0);
        lv_obj_set_style_text_color(row.name, colorFromHex(theme.text), 0);
    }

    if (search_panel_) {
        lv_obj_set_style_bg_color(search_panel_, colorFromHex(theme.panel), 0);
        lv_obj_set_style_bg_opa(search_panel_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(search_panel_, colorFromHex(theme.panel_border), 0);
    }
    if (search_title_) {
        lv_obj_set_style_text_color(search_title_, colorFromHex(theme.text), 0);
    }
    if (search_query_label_) {
        lv_obj_set_style_text_color(search_query_label_, colorFromHex(theme.subdued), 0);
    }
    if (search_query_value_) {
        lv_obj_set_style_text_color(search_query_value_, colorFromHex(theme.text), 0);
    }
    if (search_filter_label_) {
        lv_obj_set_style_text_color(search_filter_label_, colorFromHex(theme.subdued), 0);
    }
    if (search_filter_value_) {
        lv_obj_set_style_text_color(search_filter_value_, colorFromHex(theme.text), 0);
    }
    if (search_hint_) {
        lv_obj_set_style_text_color(search_hint_, colorFromHex(theme.subdued), 0);
    }
    if (search_status_) {
        lv_obj_set_style_text_color(search_status_, colorFromHex(theme.subdued), 0);
    }
    if (search_results_panel_) {
        lv_obj_set_style_bg_color(search_results_panel_, colorFromHex(theme.panel), 0);
        lv_obj_set_style_bg_opa(search_results_panel_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(search_results_panel_, colorFromHex(theme.panel_border), 0);
    }
    if (search_results_title_) {
        lv_obj_set_style_text_color(search_results_title_, colorFromHex(theme.text), 0);
    }
    if (search_results_status_) {
        lv_obj_set_style_text_color(search_results_status_, colorFromHex(theme.subdued), 0);
    }
    if (delete_panel_) {
        lv_obj_set_style_bg_color(delete_panel_, colorFromHex(theme.panel), 0);
        lv_obj_set_style_bg_opa(delete_panel_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(delete_panel_, colorFromHex(theme.accent), 0);
    }
    if (delete_title_) {
        lv_obj_set_style_text_color(delete_title_, colorFromHex(theme.text), 0);
    }
    if (delete_station_) {
        lv_obj_set_style_text_color(delete_station_, colorFromHex(theme.accent), 0);
    }
    if (delete_hint_) {
        lv_obj_set_style_text_color(delete_hint_, colorFromHex(theme.subdued), 0);
    }
    for (const auto& row : search_rows_) {
        if (!row.container) {
            continue;
        }
        lv_obj_set_style_bg_color(row.container, colorFromHex(theme.row), 0);
        lv_obj_set_style_bg_opa(row.container, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(row.container, colorFromHex(theme.accent), 0);
        lv_obj_set_style_text_color(row.index, colorFromHex(theme.subdued), 0);
        lv_obj_set_style_text_color(row.name, colorFromHex(theme.text), 0);
    }

    syncSettingsFocus();
    syncSearchFocus();
}

void OtrDeviceScreen::settingsButtonEvent(lv_event_t* event)
{
    auto* self = static_cast<OtrDeviceScreen*>(lv_event_get_user_data(event));
    if (self) {
        self->toggleSettings();
    }
}

void OtrDeviceScreen::settingsCloseEvent(lv_event_t* event)
{
    auto* self = static_cast<OtrDeviceScreen*>(lv_event_get_user_data(event));
    if (self) {
        self->showSettings(false);
    }
}

void OtrDeviceScreen::render(const PlaybackModel& playback, const BatterySnapshot& battery)
{
    if (!root_) {
        return;
    }

    pollSearch(playback);

    const auto now = std::chrono::steady_clock::now();
    if (screensaver_mode_ != ScreensaverMode::Off && !screensaver_active_ && !settings_visible_ &&
        !searchVisible() && !deleteConfirmVisible()) {
        const auto timeout = timeoutDuration(screensaver_timeout_);
        if (timeout.count() > 0 && last_activity_.time_since_epoch().count() > 0 &&
            now - last_activity_ >= timeout) {
            screensaver_active_ = true;
            syncScreensaverState();
        }
    }
    if (screensaver_mode_ == ScreensaverMode::Off && screensaver_active_) {
        screensaver_active_ = false;
        syncScreensaverState();
    }

    const PlaybackSnapshot snapshot = playback.snapshot();
    const std::vector<Station> stations = playback.stations();
    const std::size_t selected = std::min(snapshot.selected_index, stations.empty() ? 0 : stations.size() - 1);
    const std::size_t window_size = std::min<std::size_t>(kVisibleRows, stations.size());
    std::size_t start = 0;
    if (stations.size() > window_size && selected >= window_size / 2) {
        start = selected - (window_size / 2);
        if (start + window_size > stations.size()) {
            start = stations.size() - window_size;
        }
    }

    const std::string station_name = stations.empty() ? std::string("No stations") : playback.selectedStation().name;
    const bool radio_view = view_mode_ == ViewMode::Radio;

    lv_label_set_text(state_, stateLabel(snapshot.state));
    lv_label_set_text(station_, station_name.c_str());
    lv_label_set_text(message_, snapshot.message.c_str());

    if (radio_station_) {
        lv_label_set_text(radio_station_, station_name.c_str());
    }
    if (radio_meta_) {
        char meta[80];
        std::snprintf(meta, sizeof(meta), "%s • %zu/%zu", stateLabel(snapshot.state),
                      stations.empty() ? std::size_t(0) : selected + 1, stations.size());
        lv_label_set_text(radio_meta_, meta);
    }
    if (radio_tuning_bar_) {
        const int tuning = stations.size() <= 1 ? 0 : static_cast<int>((selected * 100) / (stations.size() - 1));
        lv_bar_set_value(radio_tuning_bar_, tuning, LV_ANIM_OFF);
    }

    if (volume_overlay_) {
        if (snapshot.volume_feedback_visible) {
            lv_obj_clear_flag(volume_overlay_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(volume_overlay_, LV_ALIGN_BOTTOM_MID, 0, -18);
            char text[32];
            std::snprintf(text, sizeof(text), "Volume %d%%%s", std::clamp(snapshot.volume, 0, 100),
                          snapshot.muted ? " (muted)" : "");
            lv_label_set_text(volume_label_, text);
            lv_bar_set_value(volume_bar_, snapshot.muted ? 0 : std::clamp(snapshot.volume, 0, 100), LV_ANIM_OFF);
        } else {
            lv_obj_add_flag(volume_overlay_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (radio_view) {
        lv_obj_align(radio_panel_, LV_ALIGN_CENTER, 0, 12);
    }

    for (std::size_t row = 0; row < rows_.size(); ++row) {
        const std::size_t index = start + row;
        const bool visible = !radio_view && row < window_size && index < stations.size();
        if (!visible) {
            lv_obj_add_flag(rows_[row].container, LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        lv_obj_clear_flag(rows_[row].container, LV_OBJ_FLAG_HIDDEN);

        const Station& station = stations[index];
        std::string index_text = std::to_string(index + 1);
        if (index_text.size() < 2) {
            index_text.insert(index_text.begin(), '0');
        }
        lv_label_set_text(rows_[row].index, index_text.c_str());
        const std::string display_name = (station.is_favorite ? "* " : "") + station.name;
        lv_label_set_text(rows_[row].name, display_name.c_str());
        lv_obj_set_pos(rows_[row].container, kListX, kListY + static_cast<int>(row) * (kRowHeight + kRowGap));
        lv_obj_set_style_bg_color(rows_[row].container,
                                  colorFromHex(index == selected ? themeInfo(theme_).colors.row_active
                                                                 : themeInfo(theme_).colors.row),
                                  0);
        lv_obj_set_style_bg_opa(rows_[row].container, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(rows_[row].container, index == selected ? 1 : 0, 0);
        lv_obj_set_style_border_color(rows_[row].container, colorFromHex(themeInfo(theme_).colors.accent), 0);
        lv_obj_set_style_text_color(rows_[row].name,
                                    colorFromHex(index == selected ? themeInfo(theme_).colors.text
                                                                   : themeInfo(theme_).colors.subdued),
                                    0);
    }

    syncSettingsVisibility();
    syncViewVisibility();
    syncSettingsLabels();
    updateScreensaverEffect();
    applyTheme();
    syncDeleteConfirmVisibility();
    syncDeleteConfirmLabels();
    renderSearch();
    syncBatteryState(battery);
}

}  // namespace otr
