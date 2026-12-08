#include "device/otr_device_screen.hpp"

#include <lvgl.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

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

lv_color_t colorFromHex(std::uint32_t value)
{
    return lv_color_hex(value);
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

bool OtrDeviceScreen::create(lv_obj_t* parent)
{
    if (!parent) {
        return false;
    }

    destroy();

    root_ = lv_obj_create(parent);
    lv_obj_remove_style_all(root_);
    lv_obj_set_size(root_, kScreenWidth, kScreenHeight);
    lv_obj_set_style_bg_color(root_, colorFromHex(0x101418), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);

    header_ = lv_obj_create(root_);
    lv_obj_remove_style_all(header_);
    lv_obj_set_size(header_, kScreenWidth, kHeaderHeight);
    lv_obj_set_style_bg_color(header_, colorFromHex(0x184b78), 0);
    lv_obj_set_style_bg_opa(header_, LV_OPA_COVER, 0);
    lv_obj_clear_flag(header_, LV_OBJ_FLAG_SCROLLABLE);

    title_ = lv_label_create(header_);
    lv_label_set_text(title_, "OTRZero");
    lv_obj_set_style_text_color(title_, colorFromHex(0xffffff), 0);
    lv_obj_set_style_text_font(title_, &lv_font_montserrat_16, 0);
    lv_obj_align(title_, LV_ALIGN_LEFT_MID, 10, 0);

    state_ = lv_label_create(header_);
    lv_label_set_text(state_, "STOPPED");
    lv_obj_set_style_text_color(state_, colorFromHex(0xffffff), 0);
    lv_obj_set_style_text_font(state_, &lv_font_montserrat_12, 0);
    lv_obj_align(state_, LV_ALIGN_RIGHT_MID, -10, 0);

    station_ = lv_label_create(root_);
    lv_label_set_text(station_, "1940s Radio");
    lv_obj_set_style_text_color(station_, colorFromHex(0x8fe3ff), 0);
    lv_obj_set_style_text_font(station_, &lv_font_montserrat_14, 0);
    lv_obj_align(station_, LV_ALIGN_TOP_LEFT, 8, 31);

    message_ = lv_label_create(root_);
    lv_label_set_text(message_, "Ready.");
    lv_obj_set_style_text_color(message_, colorFromHex(0x9fa7b2), 0);
    lv_obj_set_style_text_font(message_, &lv_font_montserrat_12, 0);
    lv_obj_align(message_, LV_ALIGN_TOP_LEFT, 8, 150);

    footer_ = lv_label_create(root_);
    lv_label_set_text(footer_, "Q/W/E or touch controls once connected");
    lv_obj_set_style_text_color(footer_, colorFromHex(0x76808a), 0);
    lv_obj_set_style_text_font(footer_, &lv_font_montserrat_10, 0);
    lv_obj_align(footer_, LV_ALIGN_BOTTOM_LEFT, 8, -4);

    for (std::size_t i = 0; i < rows_.size(); ++i) {
        rows_[i].container = lv_obj_create(root_);
        lv_obj_remove_style_all(rows_[i].container);
        lv_obj_set_size(rows_[i].container, kListWidth, kRowHeight);
        lv_obj_set_style_bg_opa(rows_[i].container, LV_OPA_COVER, 0);
        lv_obj_clear_flag(rows_[i].container, LV_OBJ_FLAG_SCROLLABLE);

        rows_[i].index = lv_label_create(rows_[i].container);
        lv_obj_set_style_text_color(rows_[i].index, colorFromHex(0x7e8793), 0);
        lv_obj_set_style_text_font(rows_[i].index, &lv_font_montserrat_10, 0);
        lv_obj_align(rows_[i].index, LV_ALIGN_LEFT_MID, 6, 0);

        rows_[i].name = lv_label_create(rows_[i].container);
        lv_label_set_long_mode(rows_[i].name, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(rows_[i].name, &lv_font_montserrat_12, 0);
        lv_obj_align(rows_[i].name, LV_ALIGN_LEFT_MID, 36, 0);
    }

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
    station_ = nullptr;
    message_ = nullptr;
    footer_ = nullptr;
    rows_ = {};
}

void OtrDeviceScreen::render(const PlaybackModel& playback)
{
    if (!root_) {
        return;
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

    lv_label_set_text(state_, stateLabel(snapshot.state));
    lv_label_set_text(station_, playback.selectedStation().name.c_str());
    lv_label_set_text(message_, snapshot.message.c_str());

    for (std::size_t row = 0; row < rows_.size(); ++row) {
        const std::size_t index = start + row;
        const bool visible = row < window_size && index < stations.size();
        if (visible) {
            lv_obj_clear_flag(rows_[row].container, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(rows_[row].container, LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        const Station& station = stations[index];
        char index_text[16];
        std::snprintf(index_text, sizeof(index_text), "%02zu", index + 1);
        lv_label_set_text(rows_[row].index, index_text);
        lv_label_set_text(rows_[row].name, station.name.c_str());
        lv_obj_set_pos(rows_[row].container, kListX, kListY + static_cast<int>(row) * (kRowHeight + kRowGap));
        lv_obj_set_style_bg_color(rows_[row].container,
                                  colorFromHex(index == selected ? 0x245a7a : 0x14181d), 0);
        lv_obj_set_style_bg_opa(rows_[row].container, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(rows_[row].container, 4, 0);
        lv_obj_set_style_pad_left(rows_[row].container, 0, 0);
        lv_obj_set_style_pad_right(rows_[row].container, 0, 0);
        lv_obj_set_style_pad_top(rows_[row].container, 0, 0);
        lv_obj_set_style_pad_bottom(rows_[row].container, 0, 0);
        lv_obj_set_style_border_width(rows_[row].container, index == selected ? 1 : 0, 0);
        lv_obj_set_style_border_color(rows_[row].container, colorFromHex(0x8fe3ff), 0);
        lv_obj_set_style_text_color(rows_[row].name, colorFromHex(index == selected ? 0xffffff : 0xd1d7de), 0);
        if (index == selected) {
            lv_obj_clear_flag(rows_[row].container, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(rows_[row].container, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

}  // namespace otr
