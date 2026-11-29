# Just Talk

Continuous dictation using ElevenLabs Scribe v3 Live for Windows and Linux. On Windows and Linux/X11, focus a text field and press the global shortcut. A short rising sound and a **Recording** indicator near the top of the active monitor mark the start. After roughly 1.5 seconds of silence (plus processing time), Just Talk pastes the finished phrase and keeps listening. After 5 seconds without recognized speech it stops sending audio automatically. Press Escape to stop sooner and finalize any remaining phrase. When the microphone stops, the indicator disappears and a short falling sound plays.

## Install on Windows

Download [JustTalkSetup.exe](https://github.com/ricardostange/just-talk/raw/refs/heads/main/downloads/JustTalkSetup.exe) and open it on 64-bit Windows 10 or 11. Setup installs for the current user and adds Just Talk to the Start menu.

## Install on Linux

On Debian/Ubuntu, install the dependencies, then download and run the installer:

```sh
sudo apt install curl python3-tk python3-websocket python3-xlib pulseaudio-utils
curl -fLO https://raw.githubusercontent.com/ricardostange/just-talk/main/install-linux.sh
bash install-linux.sh
```

The script downloads the current `main` build sources from GitHub and installs for the current user, without `sudo`. Open **Just Talk** from the applications menu or run `~/.local/bin/just-talk`. Run the script again to update. Other distributions need the equivalent packages and a PulseAudio-compatible audio server (PulseAudio or PipeWire with `pipewire-pulse`).

- **X11:** Use `Ctrl+Shift+F8` to start by default, then Escape to stop. **Start listening** in the app is a clipboard-only alternative.
- **Wayland:** Requires XWayland to display the app. Install `wl-clipboard` (e.g. `sudo apt install wl-clipboard`), use **Start listening** and **Stop listening**, then paste manually with `Ctrl+V`. Global shortcuts and automatic paste are not available in this mode.

To uninstall, remove `~/.local/bin/just-talk` and `just-talk.desktop` from `${XDG_DATA_HOME:-$HOME/.local/share}/applications`. To also remove saved settings and the API key, delete `just-talk/settings.json` from `${XDG_CONFIG_HOME:-$HOME/.config}`.

## Settings

Open Just Talk, enter your ElevenLabs API key, and choose **Save settings**. Windows uses Credential Manager. Linux stores the key in the settings file mentioned above, readable and writable only by the current user (mode `0600`), not encrypted. Keep the app running to use dictation.

**Start shortcut** accepts combinations such as `Ctrl+Shift+Space`. The default is `Ctrl+Alt+F8` on Windows and `Ctrl+Shift+F8` on Linux/X11. Just Talk streams microphone audio to Scribe v3 Live while listening, uses automatic language detection, and enables `no_verbatim` to reduce hesitations and false starts. It does not run a second transcription pass.

The app pastes text, but never presses Enter to send it. If the original window is not focused when a phrase is ready, the app copies the unpasted text instead and stops pasting for that session. **Copy last transcript** retrieves the entire transcript. Dictation requires internet access and an ElevenLabs key with speech-to-text access.

## Build

- **Windows:** Run `./build.ps1` from the project root with MinGW-w64 and PowerShell.
- **Linux:** Run `./build-linux.sh` to create `out/just-talk-linux.pyz`. With the runtime dependencies installed, run it directly or install it with `./install-linux.sh --local out/just-talk-linux.pyz`.

GitHub Actions uploads the Windows installer and Linux build as workflow artifacts.
