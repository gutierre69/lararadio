# LaraRadio

[🇧🇷 Português](README.pt-BR.md) | [🇪🇸 Español](README.es.md)

LaraRadio is a lightweight and efficient radio automation software designed for Linux systems.
It focuses on simplicity, performance, and reliability for small to medium radio stations.

---

## Overview

LaraRadio was designed with a pragmatic engineering mindset:

- Minimal CPU and RAM footprint
- Native Linux execution (no heavy runtimes)
- Deterministic audio playback
- Modular and extensible architecture

---

## Tech Stack

### C++
The core is implemented in modern C++, providing:

- High performance and low latency
- Fine-grained control over memory and threads
- Predictable real-time behavior

### Qt 6
Qt is used for the GUI layer:

- Event-driven architecture
- Clean separation between UI and logic
- Cross-platform potential (future)

### FFmpeg
Handles decoding and playback:

- Wide format support (MP3, AAC, OGG, etc.)
- Mature and battle-tested
- Streaming-ready

---

## Build Instructions

### Requirements

- GCC 11+ or Clang
- CMake 3.16+
- Qt 6.8+ (Quick, Widgets, Multimedia, MultimediaWidgets)
- TagLib
- FFmpeg runtime support for Qt Multimedia

### Ubuntu example

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-declarative-dev qt6-multimedia-dev libtag1-dev ffmpeg
```

If your Ubuntu release does not provide Qt 6.8 or newer, install Qt from the official Qt installer and make sure CMake can find that Qt installation.

### Build

```bash
git clone https://github.com/gutierre69/lararadio.git
cd lararadio

mkdir build
cd build

cmake ..
cmake --build . -j$(nproc)
```

### Run

```bash
./appLaraRadio
```

---

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| `Space` | Play / stop |
| `Enter` | Play the highlighted playlist item; outside the playlist, play/resume |
| `P` | Pause / resume (toggle) |
| `S` | Stop |
| `N` | Next track; stops at the end of the playlist |
| `R` | Start / stop session recording (toggle) |
| `T` / `F8` | Toggle microphone |
| `Alt+Right` | Add the track selected in Music or Jingles to the playlist |
| `Del` | Remove the playlist item or clear the focused cart wall slot |
| `Ctrl+X` / `Ctrl+C` / `Ctrl+V` | Cut / copy / paste in the focused region |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / redo |
| `Ctrl+D` | Duplicate selected playlist items |
| `Ctrl+A` | Select all in the focused region |
| `F5` | Refresh the file lists |
| `1`–`9` and `0` | Play/stop cart wall buttons 1–9 and 10 (`0` = button 10) |
| `F3` | Jump to jingles and commercials |
| `F4` | Jump to music |
| `F6` | Jump to playlist |
| `F9` | Jump to the cart wall (arrow keys navigate the slots) |
| `Ctrl+O` | Load playlist |
| `Ctrl+S` | Save playlist |
| `Ctrl+N` | Clear playlist |
| `Ctrl+Q` | Quit |
| `Ctrl+,` | Settings |
| `Alt+F10` | Maximize / restore the window |
| `F11` | Enter / leave full screen |
| `F1` | Tutorial (already available) |

Playback shortcuts are also listed in the **Playback** menu. With a track selected in Music or Jingles, `Alt+Right` does the same as the Add button and works even while the list has focus; `Del` removes the selected playlist item or clears the focused cart wall slot. In the playlist, `Enter` plays the row highlighted with the arrow keys, and `N` stops playback after the last track instead of wrapping to the first one.

The window is resizable and the whole interface scales proportionally. Use **View > Maximize/Restore** (`Alt+F10`) or **Full screen** (`F11`); the title-bar Maximize button and double-click also work. The window size and state are remembered between runs.

### Editing, clipboard, and sending

- The **Music**, **Jingles**, **Playlist**, and **Cart wall** lists have context menus (right-click) with **Cut**, **Copy**, **Paste**, **Duplicate**, **Delete**, and **Send to**.
- The clipboard is internal: cutting or copying playlist items or cart wall slots never changes the files on disk.
- Use `Ctrl`/`Shift` + click to select several items. `Ctrl+A` selects everything in the focused region.
- **Send to → Playlist** offers **Beginning**, **After selection**, **End**, and **As next**.
- **Send to → Cart wall** fills slots 1 to 10 starting at the chosen slot. The submenu is always enabled and lists all 10 slots; if the selection is a folder, its audio files fill the following slots. If any destination slot already contains audio, a single confirmation asks before replacing it.
- When sending to the cart wall with a slot focused, that slot is the destination while the selection made in Music/Jingles/Playlist remains the source; without a focused slot, the app opens the starting slot picker.
- Playlist items and cart wall slots support undo/redo (`Ctrl+Z` / `Ctrl+Shift+Z`).

Moving files on disk and updating references when a file is moved are planned for a later phase; in this phase, cut/copy/paste only affects the internal lists.

`Tab` walks through the regions in a logical order: Music → Jingles and commercials → playlist actions → Playlist → transport/microphone → controls → cart wall buttons. `Shift+Tab` walks backwards.

In the cart wall region, `Tab` enters once: use `←`/`→` (or `↑`/`↓`) to choose a button, `Home`/`End` for the first/last one, and `Space`/`Enter` to play/stop. `Tab`/`Shift+Tab` leave the region to the next/previous one.

When a button has focus, `Space` and `Enter` activate **that button** — the global shortcut no longer swallows the key. Outside buttons, `Space` still plays/stops and `Enter` still plays/resumes.

## Session recording

- Press `R` to start and stop recording, or use **Session > Start recording**. `R` is a toggle, in the style of Audacity: the same key starts and stops the recording.
- The recorder saves the **LaraRadio output** (music, time signal and cart wall) to WAV, summing the sources that are playing.
- The **microphone voice** is also recorded when **Include microphone** is checked in **Settings > Session recording**. Capture uses the device selected in the **Device** field (or the system default) and only enters the WAV while the microphone is on (`T`/`F8`); when it is off, the audio is discarded, matching what the operator hears. If the device fails, recording continues without voice and the error is written to the CSV log and announced.
- Audio is written in 60-minute blocks by default (`_parteNN` suffix); each block is a valid WAV file. The block duration, sample rate (44.1/48 kHz), channels (mono/stereo), minimum free space, microphone option and input device are configured in **Settings > Session recording**. Inputs running at a different rate are resampled to the recording format.
- A CSV log (`data_hora;evento;detalhes`, UTF-8 with BOM) records the session start and end, tracks/artists, playback events, microphone, cart wall, time signal and errors.
- The window shows an accessible **● Recording HH:MM:SS** indicator while recording is active.
- Enable **Start recording on first play** to arm the recorder: it starts automatically with the first playback and stops when LaraRadio closes. Closing the app always finishes an active recording.
- Free disk space is checked before and during the session. If space runs low or a write fails, the error is announced and recording stops.
- Recording keeps music and voice aligned even when the interface is busy: if the recorder tick runs late, silence is not inserted ahead of the audio buffers already queued, and the microphone does not lose frames when its buffers are smaller than the music ones. The recording matches the real session duration logged in the CSV.

> **Validation note:** recording has been tested with the automated suite and one short real session. Longer sessions (1–2 hours), different microphones and rates, device switching and screen reader use should be validated before treating it as stable. See section 9.3 of the report.

- Use **Session > Open recordings folder** (also available in Settings) to open the destination folder. The default folder is `~/LaraRadio/gravacoes`.

## Accessibility

- Icon-only buttons have accessible names and descriptions (`accessibleName` / `accessibleDescription`), so screen readers (Orca, NVDA) announce **Play**, **Stop**, **Next track**, **Microphone** etc. instead of just "button".
- Buttons also have a `toolTip` with the action and its shortcut.
- The lists (Music, Jingles and commercials, Playlist), the sliders and the displays have accessible names and descriptions.
- The session recording indicator and the **Session** menu are accessible; when recording starts, stops or rotates to a new block, the event is announced to screen readers.
- The cart wall buttons are announced as **Cart wall 1** … **Cart wall 10**.
- The VU meters are identified per channel (left/right).
- In the **Settings** dialog, path and timing fields have accessible names, the folder buttons are announced by their function, and labels are associated with their fields (`buddy`). The folder buttons use the bundled icon (no dependency on the system theme), show a visible focus ring, and open the picker with `Enter` or `Space`. The **Include microphone** option and the **Device** field also have accessible names and descriptions; the device selector is disabled when no audio input is available.
- The `Tab` focus order is logical and read-only displays are removed from the navigation.

---

## Distribution

- AppImage (primary)
- Flatpak (planned)

### AppImage without `libfuse2`

The type2 AppImage runtime uses the `fusermount` helper (libfuse2) to mount the image. On distributions that only ship FUSE 3, this can trigger the library installation prompt. Two ways to avoid it:

```bash
# No mounting: extract and run (does not need libfuse2)
APPIMAGE_EXTRACT_AND_RUN=1 ./LaraRadio-atalhos-teste.AppImage

# Or use the included launcher, which does this automatically when needed
./LaraRadio-atalhos-teste.sh
```

To keep native mounting (faster startup), install `libfuse2` (Ubuntu 22.04) or `libfuse2t64` (Ubuntu 24.04+/Debian 13+).

---

## Contributing

We welcome contributions:

- Bug fixes
- Performance improvements
- UI/UX enhancements
- New features

---

## Website

https://lararadio.com
