#include "core/otr_app.hpp"

#include "models/station_library.hpp"
#include "ui/device_keys.hpp"

#include <cctype>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

namespace otr {
namespace {

#if !OTR_USE_LVGL
bool isInteractiveInput()
{
#if defined(__unix__) || defined(__APPLE__)
    return ::isatty(STDIN_FILENO) != 0;
#else
    return true;
#endif
}

std::uint32_t commandToKey(const std::string& command)
{
    if (command.empty()) {
        return 0;
    }

    const char key = static_cast<char>(std::tolower(static_cast<unsigned char>(command.front())));
    switch (key) {
        case 'f': return device_key::Up;
        case 'x': return device_key::Down;
        case 'z': return device_key::Left;
        case 'c': return device_key::Right;
        case 'q': return device_key::PlayPause;
        case 'w': return device_key::Previous;
        case 'e': return device_key::Next;
        case 'p': return device_key::Previous;
        case 'n': return device_key::Next;
        case 'a': return device_key::Mute;
        case 's': return device_key::VolumeDown;
        case 'd': return device_key::VolumeUp;
        case 'h': return device_key::Help;
        case ' ': return device_key::Space;
        case '4': return device_key::Key4;
        case '5': return device_key::Key5;
        case '6': return device_key::Key6;
        case '7': return device_key::Key7;
        case '8': return device_key::Key8;
        default: return 0;
    }
}
#endif

}  // namespace

OtrApp::OtrApp(OtrConfig config)
    : config_(std::move(config)),
      stations_(defaultStations()),
      playback_(stations_)
{
}

int OtrApp::run()
{
    printBanner();

#if OTR_USE_LVGL
    OtrDeviceApp device_app(config_, stations_);
    return device_app.run();
#else
    if (!stations_.empty()) {
        std::cout << "Loaded " << stations_.size() << " OTR stations\n";
    }

    if (!isInteractiveInput()) {
        playback_.update();
        ui_.draw(std::cout, playback_);
        std::cout << "\nNon-interactive run: UI shell preview only.\n";
        return 0;
    }

    ui_.drawHelp(std::cout);
    ui_.draw(std::cout, playback_);

    std::cout << "\nEnter command (help / quit): ";
    std::string command;
    while (std::getline(std::cin, command)) {
        if (command == "stop" || command == "esc" || command == "escape") {
            ui_.handleKey(device_key::Escape, playback_);
        } else if (command == "quit" || command == "exit") {
            std::cout << "Bye.\n";
            break;
        } else if (command == "help" || command == "?") {
            ui_.drawHelp(std::cout);
        } else if (command.size() == 1 && std::isdigit(static_cast<unsigned char>(command.front()))) {
            const std::size_t number = static_cast<std::size_t>(command.front() - '0');
            if (number == 0) {
                playback_.selectStation(9);
            } else {
                playback_.selectStation(number - 1);
            }
        } else {
            const std::uint32_t key = commandToKey(command);
            if (key == 0) {
                std::cout << "Unknown command: " << command << "\n";
                ui_.drawHelp(std::cout);
            } else if (key == device_key::Help) {
                ui_.drawHelp(std::cout);
            } else {
                if (!ui_.handleKey(key, playback_)) {
                    std::cout << "Command not handled.\n";
                }
            }
        }

        playback_.update();
        ui_.draw(std::cout, playback_);
        std::cout << "\nEnter command (help / quit): ";
    }

    return 0;
#endif
}

void OtrApp::printBanner() const
{
    std::cout << config_.app_name << " v0.1.0\n";
    std::cout << "CardputerZero OTR radio UI shell\n\n";
}

}  // namespace otr
