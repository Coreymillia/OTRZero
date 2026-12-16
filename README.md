# OTRZero

OTRZero is a CardputerZero old-time radio streamer app.

Current status: V1 is ready for the CardputerZero developer portal and AppLaunch packaging.

It is now a working AppLaunch foreground app with:

- on-device station list
- a vintage-style secondary radio view
- play / stop / next / previous controls
- volume up / down with visible feedback
- custom stream URL entry
- screensaver timeout settings
- a manual screen-blank hotkey
- AppLaunch packaging for normal launcher use alongside other apps

The app uses `ffplay` as the current stream backend, so the device must have `ffmpeg`/`ffplay` and working audio output available. The audio follows the device’s normal Linux/PulseAudio/PipeWire routing, so if you plug in the 3.5 mm jack it should play through whatever sink the system selects.

## Current status

V1 is in a good finished state for the app store submission:

- station browsing and playback are working on-device
- the custom URL box works and adds stations to the built-in list session
- a simple settings menu is in place
- 6 theme presets are available, with a vintage radio console default
- the vintage radio view is present as the alternate skin/layout
- battery level is shown in the top bar when available
- screensaver mode and timeout options are available
- the app is packaged as a normal foreground launcher app

## Device photos

These images were taken from the current device build.

| Screensaver | Station list | Radio view | Settings |
| --- | --- | --- | --- |
| ![OTRZero screensaver](Images/IMG_20261208_133209527_HDR.jpg) | ![OTRZero station list](Images/IMG_20261208_133357770_HDR.jpg) | ![OTRZero radio view](Images/IMG_20261208_133340365_HDR.jpg) | ![OTRZero settings menu](Images/IMG_20261208_133242862_HDR.jpg) |

## Controls

### Main screen

- `F / X / Z / C` — up / down / left / right on-device navigation
- `Tab` or `Menu` — open settings
- `8` — toggle screensaver
- `Enter` — play / stop current station depending on state
- `Esc` — stop playback, or quit when already stopped

### Settings menu

- `Up / Down` — move between rows
- `Left / Right` — change the selected setting where applicable
- `Enter` — activate the selected row
- `Esc` or `Menu` — close settings

Settings currently include:

- View: list or radio view
- Theme: color palettes, including the vintage radio console skin
- Screensaver: Off, Wave, Matrix, Orbit, Bounce, Retro
- Timeout: 15s, 30s, 1m, 5m, off
- URL: enter a custom direct stream URL

### URL entry

The custom URL field accepts direct stream URLs, such as:

- `http://.../stream`
- `https://.../radio.mp3`
- some `.m3u` / `.pls` playlist links

A URL is handed directly to `ffplay`, so it needs to be an actual audio stream endpoint, not a normal web page.

## Built-in stations

The default station library currently includes a larger OTR-focused set, including:

- 1940s Radio
- American Comedy
- American Classics
- Jazz Central
- Comedy Gold
- Mystery Radio
- Crime & Suspense
- Crime Radio
- Adventure Stories
- Drama Radio
- Nostalgia Lane
- Science Fiction
- Horror Theatre
- Suspense 24/7
- Tacoma Noir - detective stories
- Creepy & Weird OTR
- Cops & Robbers - police procedurals
- Old Time Radio KOTR

More stations can be added later, and the custom URL entry lets you test new streams immediately in the current session.

## Build and run

The build now links `libcurl` for Radio Browser station search. Install the
libcurl development headers first (for example `libcurl4-openssl-dev` on
Debian/Raspbian); the runtime package depends on `libcurl4t64`.

### Host preview

```bash
cmake -S . -B build-host
cmake --build build-host -j4
./build-host/OTRZero
```

### Device / LVGL build

```bash
cmake -S . -B build -DOTR_USE_LVGL=ON
cmake --build build -j4
```

If keypad auto-detection misses the Cardputer input node, set:

```bash
INPUT_DEV=/dev/input/eventX
```

before launching.

## AppLaunch packaging

OTRZero follows the CardputerZero AppBuilder layout:

- `app-builder.json` for store metadata
- `packaging/meta.env` for package identity and launcher settings
- `packaging/build.sh` and `packaging/stage.sh` for the `.deb` build flow
- `packaging/icon.png` plus `screenshot/otrzero-main.png`
- LVGL `FetchContent` wiring for the device build path

To build the AppLaunch package locally:

```bash
./AppBuilder-main/scripts/pack-deb.sh .
```

That produces an APPLaunch-compatible `.deb` under `dist/`.

The package is configured as a normal foreground app, not a boot daemon, so it runs alongside the other launcher apps.

The portal/AppStore metadata lives in `app-builder.json`. For submission, the important pieces are the store summary, 320×170 screenshots, square icon, license, author, share code, and permissions flags. OTRZero now matches that structure.

To install on the device:

```bash
scp dist/otrzero_1.0.0-m5stack1_arm64.deb pi@<device-ip>:/tmp/
ssh pi@<device-ip> "sudo dpkg -i /tmp/otrzero_1.0.0-m5stack1_arm64.deb && sudo systemctl restart APPLaunch.service"
```

## Design notes

- The current audio path is intentionally simple and reliable: `ffplay` + stream URL
- The LVGL device path is kept separate from the lightweight host preview path
- The screensaver now has several selectable animations inspired by the older Waveshare examples, including a retro geometry style
- Custom URLs are powerful, but they can be messy if entered incorrectly

## Future ideas

Nothing here is promised, but the next ideas we may explore are:

- station delete/remove from the main screen
- duplicate URL detection or replace/merge behavior
- better screensaver animations, such as sine wave, VU meter, or matrix-style visuals
- more polished radio skins
- Bluetooth audio features
- additional station categories beyond old-time radio
- better persistence for user-added stations and settings
- a WebUI for easier editing and management

## Reference projects

- `Music-main/` — CardputerZero Music app, used to identify the framework and playback stack
- `../DaliCam/` — packaging and app-structure reference
- `../YouTube-Pi/` — OTR station URLs and raw stream examples
- `./AppBuilder-main/` — AppLaunch packaging examples and manifest schema

MIT license. 
