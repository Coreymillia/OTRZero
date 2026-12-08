#include "ui/otr_ui_shell.hpp"

#include "ui/device_keys.hpp"

#include <algorithm>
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

bool OtrUiShell::handleKey(std::uint32_t key, PlaybackModel& playback) const
{
    switch (key) {
        case device_key::Up:
        case device_key::Left:
        case device_key::Previous:
            playback.selectPrevious();
            return true;
        case device_key::Down:
        case device_key::Right:
        case device_key::Next:
            playback.selectNext();
            return true;
        case device_key::Enter:
        case device_key::Space:
        case device_key::PlayPause:
            playback.togglePlayback();
            return true;
        case device_key::Key4:
        case device_key::Escape:
            playback.stop();
            return true;
        case device_key::Key5:
            playback.selectPrevious();
            return true;
        case device_key::Key6:
            playback.togglePlayback();
            return true;
        case device_key::Key7:
            playback.selectNext();
            return true;
        case device_key::VolumeDown:
            playback.setVolume(playback.snapshot().volume - 1);
            return true;
        case device_key::VolumeUp:
            playback.setVolume(playback.snapshot().volume + 1);
            return true;
        case device_key::Mute:
            playback.setMuted(!playback.snapshot().muted);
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
    out << "║ Volume : " << std::left << std::setw(38) << (std::to_string(snapshot.volume) + "/10") << "║\n";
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
        out << (active ? "║▶" : "║ ") << std::right << std::setw(2) << (index + 1) << ". "
            << std::left << std::setw(33) << item.name << (active ? "║" : "║") << "\n";
    }

    if (stations.empty()) {
        out << "║  No stations loaded                             ║\n";
    }

    out << "╟──────────────────────────────────────────────────╢\n";
    out << "║ F/X/Z/C nav | Q play | W prev | E next | A mute ║\n";
    out << "║ S vol- | D vol+ | Space toggle | H help | quit   ║\n";
    out << "╚══════════════════════════════════════════════════╝\n";
}

void OtrUiShell::drawHelp(std::ostream& out) const
{
    out << "\nOTRZero device key map:\n";
    out << "  f / x / z / c   - device nav alias (up/down/left/right)\n";
    out << "  n / p           - next / previous station (host alias)\n";
    out << "  q               - play/pause\n";
    out << "  w               - previous station\n";
    out << "  e               - next station\n";
    out << "  a               - mute toggle\n";
    out << "  s               - volume down\n";
    out << "  d               - volume up\n";
    out << "  space           - play/pause\n";
    out << "  help            - show help\n";
    out << "  stop / esc      - stop playback\n";
    out << "  quit            - exit the app\n\n";
}

}  // namespace otr
