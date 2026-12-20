# OTRZero

OTRZero is a CardputerZero old-time radio streamer app.

Current release: v1.1.2 is ready for the CardputerZero developer portal and AppLaunch packaging.

It is now a working AppLaunch foreground app with:

- on-device station list
- a shortwave-cabinet Radio view with dial, needle, speaker grille, tuning knob, signal meter, and indicator lamp
- a modern Now Playing card view with station initials, metadata, favorite marker, volume bar, and an audio-reactive spectrum strip
- a Winamp-style view with LCD marquee, LED spectrum, transport icons, and volume bar
- a Deck (cassette) view with spinning reels whose tape pack follows station position, label strip, transport icons, and counter
- Radio Browser station search with OTR tag and general search modes
- persistent favorites, custom URLs, and user station deletion
- play / stop / next / previous controls
- volume up / down with visible feedback
- full-screen text-free screensavers: Scope, Rain, Orbit, Pulse, CRT, Tetriminos, Plasma, Fractal, Spectrum, VU, S-Meter, Waterfall
- audio-reactive screensavers driven by the device audio output monitor (Scope waveform, Rain, Orbit, Pulse, Spectrum, VU, S-Meter, Waterfall)
- screensaver timeout settings and a manual screen-blank hotkey
- Tetris vs CPU game with start-menu level/speed selection, on-device collapsible Controls key remapping, and radio audio continuing in the background
- AppLaunch packaging for normal launcher use alongside other apps

The app uses `ffplay` as the current stream backend, so the device must have `ffmpeg`/`ffplay` and working audio output available. The audio follows the device’s normal Linux/PulseAudio/PipeWire routing, so if you plug in the 3.5 mm jack it should play through whatever sink the system selects.

## Current status

V1 is in a good finished state for the app store submission:

- station browsing, search, favorites, deletion, and playback are working on-device
- custom URL entry, search results, and favorites persist through the local playlist repository
- a settings menu provides view, theme, screensaver, timeout, URL, search, QR, and Games controls
- 6 theme presets are available, with a vintage radio console default
- the Radio view uses a shortwave cabinet layout driven by the active theme colors
- battery level is shown in the top bar when available
- full-screen screensaver modes and timeout options are available
- the app is packaged as a normal foreground launcher app

## Device photos

These images were captured from the device build.

| Screensaver | Station list | Station search |
| --- | --- | --- |
| ![OTRZero screensaver](Images/IMG_20261216_093637129_HDR.jpg) | ![OTRZero station list](Images/IMG_20261216_093650946_HDR.jpg) | ![OTRZero station search](Images/IMG_20261216_093827001_HDR.jpg) |

| Radio view | Settings |
| --- | --- |
| ![OTRZero radio view](Images/IMG_20261208_133340365_HDR.jpg) | ![OTRZero settings menu](Images/IMG_20261208_133242862_HDR.jpg) |

## Controls

### Main screen

- `F / X` — previous / next station
- `Z / C` — cycle views (List, Radio, ...)
- `Tab` or `Menu` — open settings
- `j` — station search (same Radio Browser search as Settings → Search)
- `G` or `Fn+U` — launch Tetris vs CPU (radio keeps playing in the background)
- `H` — toggle the key sheet / help overlay
- `8` — toggle screensaver
- `Enter` — play / stop current station depending on state
- `Esc` — stop playback, or quit when already stopped
- `Backspace` — delete selected station when stopped; confirm with `Y` or cancel with `N` / `Esc`

### Search results

- `Enter` — add station to the playlist, select it, and play
- `A` or `5` — toggle favorite on the selected station
- `Esc` — return to the search input
- Typing a name searches Radio Browser; leaving the query blank with the OTR filter finds OTR stations

### Settings menu

- `Up / Down` — move between rows
- `Left / Right` — change the selected setting where applicable
- `Enter` — activate the selected row
- `Esc` or `Menu` — close settings

Settings currently include:

- View: List, Radio, Now Playing, Winamp, or Deck (Z/C cycles views on the main screen)
- Theme: Console, Classic, Amber, Forest, Indigo, or Rose
- Screensaver: Off, Scope, Rain, Orbit, Pulse, CRT, Tetriminos, Plasma, Fractal, Spectrum, VU, S-Meter, Waterfall
- Timeout: 15s, 30s, 1m, 5m, off
- URL: enter and persist a custom direct stream URL
- Search: search Radio Browser with optional OTR tag preset
- QR Codes: full-screen QR overlay for the eBay store, YouTube channel, and OTRZero GitHub repo
- Games: launch Tetris vs CPU (start menu lets you pick Start level, Speed, and the collapsible Controls key remap panel)

### Tetris

Launch Tetris vs CPU from `Settings → Games → Enter`, or from the main screen with `G` / `Fn+U`. The radio stream keeps playing while you play; audio only stops when you stop it from the main screen.

- Start menu: `Up / Down` selects Start level, Speed, or Controls; `Left / Right` changes the value; `Enter` starts.
- On-device Controls panel: select `Controls` in the start menu and press `Enter` or `Right` to expand it. `Up / Down` picks an action, `Enter` captures a new key, `Esc` or `Left` collapses back to the menu. Duplicate bindings are rejected.
- Key settings (and start level/speed defaults) are saved to `$XDG_DATA_HOME/otrzero/tetris.ini` (or `~/.local/share/otrzero/tetris.ini`).
- In game: `Esc` exits back to where you launched it; `Enter` restarts from the game-over screen. Default keys: `A` left, `D` right, `S` soft drop, `Space` hard drop, `W` rotate CW, `Q` rotate CCW, `C` hold.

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

Built-in and user-added stations can be deleted from the main screen while stopped; deletions and favorites persist across restarts. Search and custom URL entry can add new stations to the playlist.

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
scp dist/otrzero_1.1.2-m5stack1_arm64.deb pi@<device-ip>:/tmp/
ssh pi@<device-ip> "sudo dpkg -i /tmp/otrzero_1.1.2-m5stack1_arm64.deb && sudo systemctl restart APPLaunch.service"
```

## Design notes

- The current audio path is intentionally simple and reliable: `ffplay` + stream URL
- The LVGL device path is kept separate from the lightweight host preview path
- Screensavers render full-screen canvas animations with no on-screen text, using the active theme's colors
- The Radio view is a full shortwave-cabinet layout rendered on canvas with theme-driven styling and playback-aware animation
- Custom URLs are powerful, but they can be messy if entered incorrectly

## Future ideas

Nothing here is promised, but the next ideas we may explore are:

- duplicate URL detection or replace/merge behavior
- a dedicated favorites view/filter
- Bluetooth audio features
- additional station categories beyond old-time radio
- persistence for theme/screensaver settings
- a WebUI for easier editing and management

## Reference projects

- `Music-main/` — CardputerZero Music app, used to identify the framework and playback stack
- `../DaliCam/` — packaging and app-structure reference
- `../YouTube-Pi/` — OTR station URLs and raw stream examples
- `./AppBuilder-main/` — AppLaunch packaging examples and manifest schema

MIT license. 
