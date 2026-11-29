# Just Talk

Push-to-talk dictation using ElevenLabs Scribe for Windows and Linux. On Windows and Linux/X11, use a global shortcut to start, watch the live preview, and press Escape to paste into the focused text field.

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

- **X11:** Use `Ctrl+Shift+F8` to start by default, then Escape to finish. If the focused X11 window changes while the transcription is finalizing, the text is copied instead of pasted automatically. The recording buttons also work without a shortcut.
- **Wayland:** Requires XWayland to display the app. Install `wl-clipboard` (e.g. `sudo apt install wl-clipboard`), use **Start recording** and **Finish recording**, then paste manually with `Ctrl+V`. Global shortcuts and automatic paste are not available in this mode.

To uninstall, remove `~/.local/bin/just-talk` and `just-talk.desktop` from `${XDG_DATA_HOME:-$HOME/.local/share}/applications`. To also remove saved settings and the API key, delete `just-talk/settings.json` from `${XDG_CONFIG_HOME:-$HOME/.config}`.

## Settings

Open Just Talk, enter your ElevenLabs API key, and choose **Save settings**. Windows uses Credential Manager. Linux stores the key in the settings file mentioned above, readable and writable only by the current user (mode `0600`), not encrypted. Keep the app running to use dictation.

- **Live only** uses Scribe v3 Live for the preview and final paste.
- **Live preview + second pass** sends the captured audio to Scribe v3 after Escape. If the second pass fails, the app uses the available live transcript.
- **Start shortcut** accepts combinations such as `Ctrl+Shift+Space`. The default is `Ctrl+Alt+F8` on Windows and `Ctrl+Shift+F8` on Linux/X11. Escape finishes either transcription mode.

The transcript stays on the clipboard. If the focused window changes during finalization, use Ctrl+V to paste it yourself. Dictation requires internet access and an ElevenLabs key with speech-to-text access. The second pass is a separate API request.

## Build

- **Windows:** Run `./build.ps1` from the project root with MinGW-w64 and PowerShell.
- **Linux:** Run `./build-linux.sh` to create `out/just-talk-linux.pyz`. With the runtime dependencies installed, run it directly or install it with `./install-linux.sh --local out/just-talk-linux.pyz`.

GitHub Actions uploads the Windows installer and Linux build as workflow artifacts.
