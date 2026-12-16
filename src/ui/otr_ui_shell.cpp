#include "ui/otr_ui_shell.hpp"

#include "ui/device_keys.hpp"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <ostream>
#include <string>
#include <vector>

namespace otr {
namespace {

const char* stateLabel(PlaybackState state)
{
    switch (state) {
        case PlaybackState::Playing: return "PLAYING";
        case PlaybackState::Paused: return "PAUSED";
        case PlaybackState::Stopped: return "STOPPED";
        case PlaybackState::Error: return "ERROR";
    }
    return "UNKNOWN";
}

}  // namespace

std::string OtrUiShell::volumeBar(int volume_percent, bool muted)
{
    const int clamped = std::clamp(volume_percent, 0, 100);
    const std::size_t filled = static_cast<std::size_t>((clamped * static_cast<int>(kVolumeBarWidth) + 50) / 100);

    std::string bar;
    bar.reserve(kVolumeBarWidth + 2 + 6);
    bar.push_back('[');
    for (std::size_t i = 0; i < kVolumeBarWidth; ++i) {
        bar.push_back(i < filled ? '#' : '-');
    }
    bar.push_back(']');
    if (muted) {
        bar += " mute";
    }
    return bar;
}

bool OtrUiShell::handleKey(std::uint32_t key, PlaybackModel& playback) const
{
    const int step = static_cast<int>(playback.volumeStep());
    const std::uint32_t normalized = key <= 0x7f ? static_cast<std::uint32_t>(std::tolower(static_cast<unsigned char>(key))) : key;
    switch (normalized) {
        case device_key::Up:
        case device_key::Left:
        case device_key::Previous:
        case 'f':
        case 'z':
        case 'p':
            playback.selectPrevious();
            return true;
        case device_key::Down:
        case device_key::Right:
        case device_key::Next:
        case 'x':
        case 'c':
        case 'n':
            playback.selectNext();
            return true;
        case device_key::Enter:
        case device_key::Space:
        case device_key::PlayPause:
        case 'q':
        case ' ': 
            playback.togglePlayback();
            return true;
        case device_key::Key4:
        case device_key::Escape:
            playback.stop();
            return true;
        case device_key::Key5:
        case 'w':
            playback.selectPrevious();
            return true;
        case device_key::Key6:
            playback.togglePlayback();
            return true;
        case device_key::Key7:
        case 'e':
            playback.selectNext();
            return true;
        case device_key::VolumeDown:
        case 's':
            playback.setVolume(playback.snapshot().volume - step);
            return true;
        case device_key::VolumeUp:
        case 'd':
            playback.setVolume(playback.snapshot().volume + step);
            return true;
        case device_key::Mute:
        case 'a':
            playback.setMuted(!playback.snapshot().muted);
            return true;
        case device_key::Menu:
        case device_key::Backspace:
        case device_key::Key8:
            return true;
        default:
            return false;
    }
}

void OtrUiShell::draw(std::ostream& out, const PlaybackModel& playback) const
{
    const PlaybackSnapshot snapshot = playback.snapshot();
    const Station& station = playback.selectedStation();
    const std::vector<Station> stations = playback.stations();
    const std::size_t selected = snapshot.selected_index;

    const std::size_t window_size = std::min<std::size_t>(kVisibleStationCount, stations.size());
    std::size_t window_start = 0;
    if (stations.size() > window_size && selected >= window_size / 2) {
        window_start = selected - (window_size / 2);
        if (window_start + window_size > stations.size()) {
            window_start = stations.size() - window_size;
        }
    }

    out << "\n╔══════════════════════════════════════════════════╗\n";
    out << "║ OTRZero  CardputerZero Radio                    ║\n";
    out << "╟──────────────────────────────────────────────────╢\n";
    out << "║ State  : " << std::left << std::setw(38) << stateLabel(snapshot.state) << "║\n";
    out << "║ Station: " << std::left << std::setw(38) << station.name << "║\n";
    out << "║ Volume : " << std::left << std::setw(38)
        << (std::to_string(snapshot.volume) + "% " + volumeBar(snapshot.volume, snapshot.muted)) << "║\n";
    out << "║ Mute   : " << std::left << std::setw(38) << (snapshot.muted ? "yes" : "no") << "║\n";
    out << "║ Msg    : " << std::left << std::setw(38) << snapshot.message << "║\n";
    out << "╟──────────────────────────────────────────────────╢\n";

    for (std::size_t row = 0; row < window_size; ++row) {
        const std::size_t index = window_start + row;
        if (index >= stations.size()) {
            break;
        }
        const Station& item = stations[index];
        const bool active = index == selected;
        const std::string item_name = (item.is_favorite ? "* " : "") + item.name;
        out << (active ? "║▶" : "║ ") << std::right << std::setw(2) << (index + 1) << ". "
            << std::left << std::setw(31) << item_name << (active ? "║" : "║") << "\n";
    }

    if (stations.empty()) {
        out << "║  No stations loaded                             ║\n";
    }

    out << "╟──────────────────────────────────────────────────╢\n";
    out << "║ F/X/Z/C nav | Q play | W prev | E next | A mute ║\n";
    out << "║ S/D vol (+/-5%) | Space toggle | Tab menu | 8 saver ║\n";
    out << "╚══════════════════════════════════════════════════╝\n";
}

void OtrUiShell::drawHelp(std::ostream& out) const
{
    out << "\nOTRZero device key map:\n";
    out << "  f / z           - previous station\n";
    out << "  x / c           - next station\n";
    out << "  n / p           - next / previous station (host alias)\n";
    out << "  q               - play/pause\n";
    out << "  w               - previous station\n";
    out << "  e               - next station\n";
    out << "  a               - mute toggle\n";
    out << "  s               - volume down (-5%)\n";
    out << "  d               - volume up (+5%)\n";
    out << "  space           - play/pause\n";
    out << "  tab / menu      - open device settings\n";
    out << "  blank / saver   - screen saver hotkey\n";
    out << "  8               - screen saver hotkey (device)\n";
    out << "  stop / esc      - stop playback\n";
    out << "  quit            - exit the app\n\n";
}

}  // namespace otr
