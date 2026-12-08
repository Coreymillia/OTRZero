#pragma once

#include "models/playback_model.hpp"

#include <array>
#include <cstddef>

#if OTR_USE_LVGL
#include <lvgl.h>
#else
struct lv_obj_t;
#endif

namespace otr {

class OtrDeviceScreen {
public:
    bool create(lv_obj_t* parent);
    void destroy();
    void render(const PlaybackModel& playback);

private:
    struct Row {
        lv_obj_t* container = nullptr;
        lv_obj_t* index = nullptr;
        lv_obj_t* name = nullptr;
    };

    static constexpr std::size_t kVisibleRows = 6;

    lv_obj_t* root_ = nullptr;
    lv_obj_t* header_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* state_ = nullptr;
    lv_obj_t* station_ = nullptr;
    lv_obj_t* message_ = nullptr;
    lv_obj_t* footer_ = nullptr;
    std::array<Row, kVisibleRows> rows_{};

    static const char* stateLabel(PlaybackState state);
};

}  // namespace otr
