# OTRZero

OTRZero is a CardputerZero old-time radio streamer app.

This repository is the new project scaffold. The audio/UI stack was just identified from the bundled CardputerZero Music app, which uses:

- LVGL for the UI
- Smooth UI Toolkit for host/device integration
- miniaudio for playback
- PulseAudio on the CardputerZero/Linux side

## V1 goal

Build a simple radio app with:

- station list on screen
- play / pause / stop
- next / previous station
- volume up / down
- current station name and status

The first working stream backend is a simple Linux process-backed player built around `ffplay` so the station controls actually start and stop live OTR audio while we finish the full device integration. It expects `ffplay`/`ffmpeg` and PulseAudio to be available on the device.

## Reference projects

- `Music-main/` — CardputerZero Music app, used to identify the framework and playback stack
- `../DaliCam/` — packaging and app-structure reference
- `../YouTube-Pi/` — OTR station URLs and raw stream examples
- `./AppBuilder-main/` — AppLaunch packaging examples and manifest schema

## Current structure

```text
OTRZero/
├── app-builder.json
├── CMakeLists.txt
├── README.md
├── lv_conf.h
├── packaging/
│   ├── app.desktop.in
│   ├── build.sh
│   ├── icon.png
│   ├── meta.env
│   ├── postinst
│   └── stage.sh
├── screenshot/
│   └── otrzero-main.png
└── src/
    ├── audio/
    │   ├── stream_player.cpp
    │   └── stream_player.hpp
    ├── core/
    │   ├── otr_app.cpp
    │   ├── otr_app.hpp
    │   ├── otr_config.cpp
    │   └── otr_config.hpp
    ├── device/
    │   ├── otr_device_app.cpp
    │   ├── otr_device_app.hpp
    │   ├── otr_device_screen.cpp
    │   ├── otr_device_screen.hpp
    │   ├── otr_graphics_hal.cpp
    │   └── otr_graphics_hal.hpp
    ├── models/
    │   ├── playback_model.cpp
    │   ├── playback_model.hpp
    │   ├── station.hpp
    │   ├── station_library.cpp
    │   └── station_library.hpp
    └── ui/
        ├── device_keys.hpp
        ├── otr_ui_shell.cpp
        └── otr_ui_shell.hpp
```

## What happens next

1. Build the CardputerZero LVGL screen path behind `OTR_USE_LVGL`.
2. Expand the stream backend with reconnect/status polish and start/stop feedback.
3. Add focus highlighting, station artwork, and playback status.
4. Polish packaging and device deployment once the app loop is stable.

## Device skeleton mode

The repository now includes a real LVGL/CardputerZero app skeleton under `src/device/`. It is disabled by default so the host preview build stays lightweight, but it can be enabled later with:

```bash
cmake -S . -B build -DOTR_USE_LVGL=ON
```

When enabled, the device path uses LVGL + Linux framebuffer input/output and the packaged build follows that same route. If keypad auto-detection ever misses the Cardputer input node, set `INPUT_DEV=/dev/input/eventX` before launching.

## AppLaunch packaging

OTRZero now follows the CardputerZero AppBuilder layout:

- `app-builder.json` for AppStore metadata and package discovery
- `packaging/meta.env` for package identity and launcher settings
- `packaging/build.sh` and `packaging/stage.sh` for the `.deb` build flow
- `packaging/icon.png` plus `screenshot/otrzero-main.png`
- LVGL `FetchContent` wiring for the device build path

To build the AppLaunch package locally from this repo, use the AppBuilder script from the cloned `AppBuilder-main` repo:

```bash
./AppBuilder-main/scripts/pack-deb.sh .
```

That produces an APPLaunch-compatible `.deb` under `dist/`. The package is configured as a normal foreground app (`background_service = false`) so it runs alongside the other AppLaunch apps rather than as a boot-time daemon.

The packaging build now targets the real CardputerZero LVGL path by default and fetches LVGL v9.2.2 through CMake `FetchContent`. It also installs a small `postinst` helper that adds the `pi` user to the `video` and `input` groups so the app can open `/dev/fb0` and the keypad without sudo. ffplay output is captured to `/tmp/otrzero-ffplay.log` for debugging if a station drops or fails to start. If you ever want the lightweight host-preview package instead, set `OTR_PACKAGE_LVGL=OFF` before invoking `pack-deb.sh`.

To install on the device:

```bash
scp dist/otrzero_0.1.0-m5stack1_arm64.deb pi@<device-ip>:/tmp/
ssh pi@<device-ip> "sudo dpkg -i /tmp/otrzero_0.1.0-m5stack1_arm64.deb && sudo systemctl restart APPLaunch.service"
```
