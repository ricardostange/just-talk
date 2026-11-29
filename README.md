# Just Talk

Continuous dictation for Windows and Linux with ElevenLabs Scribe v3 Live or local Whisper Small Q8. On Windows and Linux/X11, focus a text field and press the global shortcut. A short rising sound and a **Recording** indicator near the top of the active monitor mark the start. After roughly 1.5 seconds of silence (plus processing time), Just Talk pastes the finished phrase and keeps listening. With the paid live service, it also stops listening after 5 seconds without speech. Press Escape to stop sooner and finalize any remaining phrase. Local dictation never stops on its own; it keeps listening until you press Escape. When the microphone stops, the indicator disappears and a short falling sound plays.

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

Open Just Talk, select a **Transcription model** and, for the local model, a **Spoken language**, then choose **Save settings**. Keep the app running to use dictation. The default, **ElevenLabs Scribe v3 Live**, needs internet access and an API key with speech-to-text access. Windows uses Credential Manager. Linux stores the key in the settings file mentioned above, readable and writable only by the current user (mode `0600`), not encrypted. Switching to Whisper preserves your saved key but does not use it. **Auto detect** keeps ElevenLabs and the local model language-independent; choosing **Português** or **English** for the local model skips detection entirely.

**Start shortcut** accepts combinations such as `Ctrl+Shift+Space`. The default is `Ctrl+Alt+F8` on Windows and `Ctrl+Shift+F8` on Linux/X11. Just Talk streams microphone audio to Scribe v3 Live while listening, uses automatic language detection, and enables `no_verbatim` to reduce hesitations and false starts. It does not run a second transcription pass.

The app pastes text, but never presses Enter to send it. If the original window is not focused when a phrase is ready, the app copies the unpasted text instead and stops pasting for that session. **Copy last transcript** retrieves the entire transcript.

### Whisper Small Q8 (local CPU)

Local mode works offline with automatic language detection, including Brazilian Portuguese, or with a fixed language from settings. It detects pauses from the microphone level, transcribes each completed phrase on the CPU, and keeps listening. On **Auto detect**, the first phrase of each listening session also detects the language; Just Talk then reuses it, which avoids a second full encoder pass per phrase and makes later phrases roughly 40% faster. Choosing **Português** or **English** skips that detection from the first phrase. Pasting takes the 1.5-second pause **plus** local processing time. There is no inactivity cutoff in this mode: the microphone stays on until you press Escape, which finalizes the last phrase. Long phrases are cut at about 25 seconds to stay inside Whisper's 30-second window.

The [multilingual Small Q8 weights (`ggml-small-q8_0.bin`, 264 MB)](https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-small-q8_0.bin) and the [whisper.cpp CLI](https://github.com/ggml-org/whisper.cpp) are optional separate downloads. Use whisper.cpp v1.9.2 or newer:

- **Linux:** Put the weights in `${XDG_DATA_HOME:-$HOME/.local/share}/whisper.cpp/models/`. Put `whisper-cli` on `PATH` or at `${XDG_DATA_HOME:-$HOME/.local/share}/whisper.cpp/build/bin/whisper-cli`. An existing local build and model in these paths are reused.
- **Windows:** Extract the contents of the `Release` folder from [whisper-bin-x64.zip](https://github.com/ggml-org/whisper.cpp/releases/download/v1.9.2/whisper-bin-x64.zip) (including `whisper-cli.exe` and the DLLs) into `%LOCALAPPDATA%\Programs\JustTalk\whisper\`. Put the weights in that same folder. Windows setup does not download or remove those optional files.

Then reopen Just Talk if necessary, select **Whisper Small Q8 (local CPU)**, and save. No API key is needed for this mode, and no audio is sent over the network.

## Build

- **Windows:** Run `./build.ps1` from the project root with MinGW-w64 and PowerShell.
- **Linux:** Run `./build-linux.sh` to create `out/just-talk-linux.pyz`. With the runtime dependencies installed, run it directly or install it with `./install-linux.sh --local out/just-talk-linux.pyz`.

GitHub Actions uploads the Windows installer and Linux build as workflow artifacts.
