#pragma once

#include "device/fractal_screensaver.hpp"
#include "device/tetriminos_screensaver.hpp"
#include "models/battery_model.hpp"
#include "models/playback_model.hpp"
#include "net/radio_browser_client.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#if OTR_USE_LVGL
#include <lvgl.h>
#else
struct lv_obj_t;
struct lv_event_t;
#endif

namespace otr {

class OtrDeviceScreen {
public:
    enum class ViewMode {
        List,
        Radio,
    };

    enum class ThemePreset {
        Console,
        Classic,
        Amber,
        Forest,
        Indigo,
        Rose,
    };

    enum class SettingsItem {
        View,
        Theme,
        Screensaver,
        Timeout,
        Url,
        Search,
        QrCodes,
        Back,
    };

    enum class ScreensaverMode {
        Off,
        Scope,
        Rain,
        Orbit,
        Pulse,
        Crt,
        Tetriminos,
        Plasma,
        Fractal,
    };

    enum class ScreensaverTimeout {
        Off,
        Seconds15,
        Seconds30,
        Minutes1,
        Minutes5,
    };

    bool create(lv_obj_t* parent);
    void destroy();
    void render(const PlaybackModel& playback, const BatterySnapshot& battery);

    bool settingsVisible() const noexcept { return settings_visible_; }
    bool searchVisible() const noexcept { return search_mode_ != SearchMode::Closed; }
    bool deleteConfirmVisible() const noexcept { return delete_confirm_visible_; }
    bool qrOverlayVisible() const noexcept { return qr_overlay_visible_; }
    bool screensaverActive() const noexcept { return screensaver_active_; }
    void noteActivity();
    void toggleScreensaver();
    void setScreensaverEnabled(bool enabled);
    void cycleScreensaverMode(int delta = 1);
    void cycleScreensaverTimeout();
    void toggleSettings();
    void showSettings(bool visible);
    void cycleView();
    void cycleTheme();
    bool handleSettingsKey(std::uint32_t key, PlaybackModel& playback);
    bool handleSearchKey(std::uint32_t key, PlaybackModel& playback);
    void requestDelete(const PlaybackModel& playback);
    bool handleDeleteConfirmKey(std::uint32_t key, PlaybackModel& playback);
    void handleQrOverlayKey(std::uint32_t key);

private:
    struct Row {
        lv_obj_t* container = nullptr;
        lv_obj_t* index = nullptr;
        lv_obj_t* name = nullptr;
    };

    enum class SearchMode {
        Closed,
        Input,
        Results,
    };

    enum class SearchFocus {
        Query,
        Filter,
    };

    static constexpr std::size_t kVisibleRows = 5;
    static constexpr std::size_t kSearchVisibleRows = 6;

    lv_obj_t* root_ = nullptr;
    lv_obj_t* header_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* state_ = nullptr;
    lv_obj_t* settings_button_ = nullptr;
    lv_obj_t* battery_frame_ = nullptr;
    lv_obj_t* battery_fill_ = nullptr;
    lv_obj_t* battery_tip_ = nullptr;
    lv_obj_t* battery_label_ = nullptr;
    lv_obj_t* battery_charge_ = nullptr;
    lv_obj_t* settings_panel_ = nullptr;
    lv_obj_t* settings_title_ = nullptr;
    lv_obj_t* settings_view_row_ = nullptr;
    lv_obj_t* settings_theme_row_ = nullptr;
    lv_obj_t* settings_screensaver_row_ = nullptr;
    lv_obj_t* settings_timeout_row_ = nullptr;
    lv_obj_t* settings_url_row_ = nullptr;
    lv_obj_t* settings_search_row_ = nullptr;
    lv_obj_t* settings_qr_row_ = nullptr;
    lv_obj_t* settings_view_value_ = nullptr;
    lv_obj_t* settings_theme_value_ = nullptr;
    lv_obj_t* settings_screensaver_value_ = nullptr;
    lv_obj_t* settings_timeout_value_ = nullptr;
    lv_obj_t* settings_view_label_ = nullptr;
    lv_obj_t* settings_theme_label_ = nullptr;
    lv_obj_t* settings_screensaver_label_ = nullptr;
    lv_obj_t* settings_timeout_label_ = nullptr;
    lv_obj_t* settings_search_label_ = nullptr;
    lv_obj_t* settings_qr_label_ = nullptr;
    lv_obj_t* settings_url_label_ = nullptr;
    lv_obj_t* settings_url_value_ = nullptr;
    lv_obj_t* settings_url_editor_ = nullptr;
    lv_obj_t* settings_search_value_ = nullptr;
    lv_obj_t* settings_qr_value_ = nullptr;
    lv_obj_t* settings_status_ = nullptr;
    lv_obj_t* settings_close_ = nullptr;
    lv_obj_t* settings_button_label_ = nullptr;
    lv_obj_t* settings_close_label_ = nullptr;
    lv_obj_t* station_ = nullptr;
    lv_obj_t* message_ = nullptr;
    lv_obj_t* footer_ = nullptr;
    lv_obj_t* volume_overlay_ = nullptr;
    lv_obj_t* volume_label_ = nullptr;
    lv_obj_t* volume_bar_ = nullptr;
    lv_obj_t* radio_panel_ = nullptr;
    lv_obj_t* radio_canvas_ = nullptr;
    lv_obj_t* radio_station_ = nullptr;
    lv_obj_t* radio_meta_ = nullptr;
    lv_obj_t* radio_frequency_ = nullptr;
    lv_obj_t* radio_hint_ = nullptr;
    lv_obj_t* screensaver_panel_ = nullptr;
    lv_obj_t* screensaver_canvas_ = nullptr;
    lv_obj_t* search_panel_ = nullptr;
    lv_obj_t* search_title_ = nullptr;
    lv_obj_t* search_query_row_ = nullptr;
    lv_obj_t* search_query_label_ = nullptr;
    lv_obj_t* search_query_value_ = nullptr;
    lv_obj_t* search_filter_row_ = nullptr;
    lv_obj_t* search_filter_label_ = nullptr;
    lv_obj_t* search_filter_value_ = nullptr;
    lv_obj_t* search_hint_ = nullptr;
    lv_obj_t* search_status_ = nullptr;
    lv_obj_t* search_results_panel_ = nullptr;
    lv_obj_t* search_results_title_ = nullptr;
    lv_obj_t* search_results_status_ = nullptr;
    lv_obj_t* delete_panel_ = nullptr;
    lv_obj_t* delete_title_ = nullptr;
    lv_obj_t* delete_station_ = nullptr;
    lv_obj_t* delete_hint_ = nullptr;
    lv_obj_t* qr_overlay_ = nullptr;
    lv_obj_t* qr_title_ = nullptr;
    lv_obj_t* qr_hint_ = nullptr;
    std::array<lv_obj_t*, 3> qr_panels_{};
    std::array<lv_obj_t*, 3> qr_labels_{};
    std::vector<std::uint16_t> screensaver_buffer_;
    std::chrono::steady_clock::time_point screensaver_last_frame_{};
    TetriminosScreensaver tetriminos_screensaver_;
    FractalScreensaver fractal_screensaver_;
    std::vector<std::uint16_t> radio_buffer_;
    std::chrono::steady_clock::time_point radio_last_frame_{};
    bool radio_has_rendered_ = false;
    ThemePreset radio_last_theme_ = ThemePreset::Console;
    int radio_last_station_index_ = -1;
    int radio_last_station_count_ = -1;
    PlaybackState radio_last_state_ = PlaybackState::Stopped;
    int radio_last_volume_ = -1;
    bool radio_last_muted_ = false;
    std::array<Row, kVisibleRows> rows_{};
    std::array<Row, kSearchVisibleRows> search_rows_{};
    bool settings_visible_ = false;
    bool custom_url_editing_ = false;
    SearchMode search_mode_ = SearchMode::Closed;
    SearchFocus search_focus_ = SearchFocus::Query;
    bool search_use_otr_preset_ = true;
    bool search_loading_ = false;
    std::string search_query_;
    std::string search_status_text_;
    std::vector<Station> search_results_;
    std::size_t search_selected_ = 0;
    RadioBrowserClient search_client_;
    bool delete_confirm_visible_ = false;
    std::string delete_target_key_;
    std::string delete_target_name_;
    bool qr_overlay_visible_ = false;
    ScreensaverMode screensaver_mode_ = ScreensaverMode::Scope;
    bool screensaver_active_ = false;
    std::string custom_url_draft_;
    ViewMode view_mode_ = ViewMode::List;
    ThemePreset theme_ = ThemePreset::Console;
    ScreensaverTimeout screensaver_timeout_ = ScreensaverTimeout::Seconds30;
    SettingsItem settings_focus_ = SettingsItem::View;
    std::chrono::steady_clock::time_point last_activity_{};

    static const char* stateLabel(PlaybackState state);
    static const char* viewName(ViewMode view);
    static const char* themeName(ThemePreset theme);
    static const char* screensaverModeName(ScreensaverMode mode);
    static const char* timeoutName(ScreensaverTimeout timeout);
    static std::chrono::milliseconds timeoutDuration(ScreensaverTimeout timeout);

    static void settingsButtonEvent(lv_event_t* event);
    static void settingsCloseEvent(lv_event_t* event);
    void syncScreensaverState();
    void syncBatteryState(const BatterySnapshot& battery);
    void syncSettingsVisibility();
    void syncViewVisibility();
    void syncSettingsLabels();
    void syncSettingsFocus();
    void syncCustomUrlEditor();
    void syncSearchVisibility();
    void syncSearchLabels();
    void syncSearchFocus();
    void openSearch();
    void closeSearch(bool return_to_settings);
    void submitSearch();
    void pollSearch(const PlaybackModel& playback);
    void renderSearch();
    void renderRadioView(const PlaybackModel& playback);
    void syncDeleteConfirmVisibility();
    void syncDeleteConfirmLabels();
    void closeDeleteConfirm();
    void syncQrOverlayVisibility();
    void openQrOverlay();
    void closeQrOverlay();
    void applyTheme();
    void updateScreensaverEffect();
};

}  // namespace otr
