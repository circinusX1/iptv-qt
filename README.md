# IPTV Stream Browser (Qt C++)


<img width="1913" height="1139" alt="image" src="https://github.com/user-attachments/assets/6cc381a7-3df1-4d42-bda1-6c4bfb4354b4" />

Desktop recreation of the PHP IPTV browser.

## Features

- Load M3U/M3U8 playlists from `streams/` directory
- Optional `cool_tv` from `data/cool-tv-channels.csv`
- Genre lookup from `data/channels.csv` (if present)
- Country/playlist filter + channel filter
- Embedded video player (Qt Multimedia / QMediaPlayer)
- Play / HDMI / CAST buttons
- Writes selected URL (or STOP) to `play/play.txt` for external scripts (e.g. Raspberry Pi mpv)
- System command preview (mpv with ALSA device based on SND checkbox)
- Dark theme matching the original

## Build

Requires Qt 6 (Widgets + Multimedia + MultimediaWidgets).

```bash
mkdir build && cd build
cmake ..
cmake --build .
# Executable is also copied to ../bin/iptv-browser
./iptv-browser
```

### Ubuntu/Debian

```bash
sudo apt install qt6-base-dev qt6-multimedia-dev libqt6multimediawidgets6 cmake build-essential
```

### Fedora

```bash
sudo dnf install qt6-qtbase-devel qt6-qtmultimedia-devel cmake gcc-c++
```

## Usage

1. Place your `.m3u` / `.m3u8` files in a `streams/` folder next to the executable (or in the working directory).
2. Optionally place `channels.csv` and `cool-tv-channels.csv` in `data/`.
3. Run the app.
4. Double-click a playlist to load channels.
5. Click **Play** to watch in the embedded player.
6. **HDMI** writes the URL to `play/play.txt` + `hdmi.txt` (for external mpv on Pi).
7. **CAST** opens the URL in the system browser (full Chromecast requires the Cast SDK / Chrome).

The `play/` directory is created automatically.

## Chromecast Support

Native Chromecast uses the official Google Cast Sender SDK via a hidden Qt WebEngine view (same API as the original PHP version).

**Requires Qt WebEngine** at build time:

```bash
# Ubuntu/Debian
sudo apt install qt6-webengine-dev libqt6webenginewidgets6

# Then rebuild
cmake -B build && cmake --build build
```

If WebEngine is not found, the app still builds and CAST falls back to opening the URL in the system browser.

### How it works
- On startup a hidden `QWebEngineView` loads `resources/cast.html`.
- The page loads Google's Cast Sender SDK and initializes the Default Media Receiver.
- Clicking **CAST** on a channel calls `startCast(url, title)` in the page, which requests a session and loads the media.
- Clicking CAST again on the same channel (or STOP) ends the session.
- Status is shown next to the top-bar Cast button.

**Note:** The Cast SDK requires a secure context. Local files are allowed in Qt WebEngine; for best results run the app from a local origin or ensure the helper page loads cleanly. Some networks may block the Cast discovery.
