# Sploink

Cross-platform program that searches audio from around the internet and returns matching clips with the spoken text.

<img src="Screenshot.png">

## Requirements

- C++ compiler
- Qt 6 
- CMake 3.20+
- ffmpeg

### Installing dependencies

**Ubuntu / Debian:**
```bash
sudo apt install qt6-base-dev qt6-webengine-dev qt6-multimedia-dev libqt6multimedia6 libqt6multimediawidgets6 cmake g++ ffmpeg
```

**macOS (Homebrew):**
```bash
brew install qt@6 ffmpeg
```

**Arch Linux:**
```bash
sudo pacman -S qt6-base cmake ffmpeg
```

## Build

```bash
mkdir build && cd build
cmake ..
cmake --build .
```

The binary is produced at `build/sploink` (Linux/macOS) or `build/sploink.exe` (Windows).

### Or you can grab the newest build from Releases.

(If youre on mac. Unsigned macOS apps are blocked by Gatekeeper, so you'll have to strip the quarantine flag: ``
xattr -dr com.apple.quarantine /Applications/Sploink.app
`` )



## Usage

1. Launch `sploink`.
2. Search.
3. A browser dialog might appear if needed for dealing with cloudflare. after verification the search automatically retries with that browser session.
7. After finding a clip you like you can either download it or drag from the download button directly into your DAW.

