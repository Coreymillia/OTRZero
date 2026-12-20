/*
 * Tetris vs CPU, adapted from DaliCam (SPDX-License-Identifier: MIT).
 */

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#if OTR_USE_LVGL
#include <lvgl.h>
#else
struct lv_obj_t;
struct lv_event_t;
struct lv_timer_t;
#endif

namespace otr {

class OtrTetrisGame {
public:
    static constexpr int kMaxLevel = 15;
    static constexpr int kLinesPerLevel = 10;
    static constexpr int kWidth = 320;
    static constexpr int kHeight = 140;

    struct Settings {
        int start_level = 1;
        std::string speed = "normal";
        std::string key_left = "a";
        std::string key_right = "d";
        std::string key_soft_drop = "s";
        std::string key_hard_drop = "space";
        std::string key_rotate_cw = "w";
        std::string key_rotate_ccw = "q";
        std::string key_hold = "c";
    };

    OtrTetrisGame();
    ~OtrTetrisGame();

    bool create(lv_obj_t* parent, int y_offset, std::function<void()> on_exit);
    void destroy();

    void open();
    void close();
    bool active() const noexcept { return active_; }
    bool visible() const noexcept;
    lv_obj_t* panel() const noexcept { return panel_; }

    void handleKey(std::uint32_t key, bool pressed);
    const Settings& settings() const noexcept { return settings_; }

private:
    struct Runtime;

    void build_ui(lv_obj_t* parent, int y_offset);
    void start_game();
    void finish_game(bool human_won);
    void exit_screen();
    void refresh_overlay();
    void refresh_menu_labels();
    void refresh_controls_labels();
    void render_canvas();
    void update_game(float dt);
    bool handle_action(std::uint32_t key);
    bool handle_repeat_token(const std::string& token);
    bool handle_menu_key(std::uint32_t key);
    bool handle_controls_key(std::uint32_t key);
    bool handle_game_over_key(std::uint32_t key);
    void handle_playing_key(std::uint32_t key);
    void load_settings();
    void save_settings() const;

    static void timer_cb(lv_timer_t* timer);
    static void repeat_timer_cb(lv_timer_t* timer);

    Settings settings_;
    std::function<void()> on_exit_;
    std::unique_ptr<Runtime> runtime_;
    lv_obj_t* panel_ = nullptr;
    lv_obj_t* canvas_ = nullptr;
    lv_obj_t* menu_overlay_ = nullptr;
    lv_obj_t* menu_title_ = nullptr;
    lv_obj_t* menu_level_label_ = nullptr;
    lv_obj_t* menu_speed_label_ = nullptr;
    lv_obj_t* menu_controls_label_ = nullptr;
    lv_obj_t* controls_overlay_ = nullptr;
    lv_obj_t* controls_title_ = nullptr;
    std::array<lv_obj_t*, 7> controls_action_labels_{};
    std::array<lv_obj_t*, 7> controls_value_labels_{};
    lv_obj_t* controls_hint_ = nullptr;
    lv_obj_t* game_over_overlay_ = nullptr;
    lv_obj_t* game_over_title_ = nullptr;
    lv_obj_t* game_over_result_ = nullptr;
    lv_obj_t* game_over_lines_ = nullptr;
    lv_obj_t* game_over_hint_ = nullptr;
    lv_timer_t* timer_ = nullptr;
    lv_timer_t* repeat_timer_ = nullptr;
    bool active_ = false;
};

}  // namespace otr
