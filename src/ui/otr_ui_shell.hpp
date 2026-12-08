#pragma once

#include "models/playback_model.hpp"

#include <cstdint>
#include <iosfwd>

namespace otr {

class OtrUiShell {
public:
    bool handleKey(std::uint32_t key, PlaybackModel& playback) const;
    void draw(std::ostream& out, const PlaybackModel& playback) const;
    void drawHelp(std::ostream& out) const;

private:
    static constexpr std::size_t kVisibleStationCount = 6;
    static constexpr std::size_t kVolumeBarWidth = 20;

    static std::string volumeBar(int volume_percent, bool muted);
};

}  // namespace otr
