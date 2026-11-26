# Just Talk

Windows push-to-talk dictation using ElevenLabs Scribe. Press a global shortcut to start, watch the live preview, and press Escape to paste into the focused text field.

## Install

Download [JustTalkSetup.exe](https://github.com/ricardostange/just-talk/raw/refs/heads/main/downloads/JustTalkSetup.exe) and open it on 64-bit Windows 10 or 11. Setup installs for the current user and adds Just Talk to the Start menu.

## Settings

Open Just Talk, enter your ElevenLabs API key, and choose **Save settings**. The key is stored in your Windows Credential Manager. Leave the app running or minimize it.

- **Live only** uses Scribe v3 Live for the preview and final paste.
- **Live preview + second pass** sends the captured audio to Scribe v3 after Escape. If the second pass fails, the app uses the available live transcript.
- **Start shortcut** accepts combinations such as `Ctrl+Alt+F8` (default) and `Ctrl+Shift+Space`. Escape finishes either mode.

The transcript stays on the clipboard. If the focused window changes during finalization, use Ctrl+V to paste it yourself. Dictation requires internet access and an ElevenLabs key with speech-to-text access. The second pass is a separate API request.

## Build

The Windows build runs with MinGW-w64 and PowerShell. From the project root, run `./build.ps1`. GitHub Actions also builds the installer and uploads it as a workflow artifact.
