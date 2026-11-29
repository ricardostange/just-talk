#!/usr/bin/env bash
set -euo pipefail

repo=https://github.com/ricardostange/just-talk
if [[ ${1:-} == --help && $# == 1 ]]; then
    printf 'Usage: bash install-linux.sh [--local PATH_TO_PYZ]\n'
    exit 0
fi
if [[ $# != 0 && ! ( $# == 2 && $1 == --local ) ]]; then
    printf 'Usage: bash install-linux.sh [--local PATH_TO_PYZ]\n' >&2
    exit 2
fi
if ! python3 -c 'import tkinter, websocket, Xlib' || ! command -v parec >/dev/null; then
    printf 'Install the Linux dependencies first. On Debian/Ubuntu:\n  sudo apt install python3-tk python3-websocket python3-xlib pulseaudio-utils curl\n' >&2
    exit 1
fi
if [[ ${XDG_SESSION_TYPE:-} == wayland || -n ${WAYLAND_DISPLAY:-} ]] && ! command -v wl-copy >/dev/null; then
    printf 'For clipboard support on Wayland, install wl-clipboard.\n' >&2
fi

stage=$(mktemp -d)
pending=''
trap 'if [[ -n $pending ]]; then rm -f -- "$pending"; fi; rm -rf -- "$stage"' EXIT
if [[ $# == 2 ]]; then
    build=$2
    if [[ ! -f $build ]]; then
        printf 'Build not found: %s\n' "$build" >&2
        exit 1
    fi
else
    printf 'Downloading Just Talk from GitHub…\n'
    curl --fail --silent --show-error --location --proto '=https' --proto-redir '=https' \
        --output "$stage/source.tar.gz" "$repo/archive/refs/heads/main.tar.gz"
    tar -xzf "$stage/source.tar.gz" -C "$stage" just-talk-main/linux just-talk-main/build-linux.sh
    build="$stage/just-talk-linux.pyz"
    bash "$stage/just-talk-main/build-linux.sh" "$build"
fi

bin="$HOME/.local/bin/just-talk"
applications="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
mkdir -p -- "$(dirname -- "$bin")" "$applications"
pending=$(mktemp "${bin}.XXXXXX")
install -m 755 -- "$build" "$pending"
mv -f -- "$pending" "$bin"
pending=''

# Quote the desktop Exec token; desktop-entry strings unescape before Exec is parsed.
exec_path=${bin//\\/\\\\\\\\}
exec_path=${exec_path//\"/\\\\\"}
exec_path=${exec_path//\$/\\\\\$}
exec_path=${exec_path//\`/\\\\\`}
exec_path=${exec_path//%/%%}
{
    printf '[Desktop Entry]\nType=Application\nName=Just Talk\nComment=Cloud and local dictation\n'
    printf 'Exec="%s"\nIcon=audio-input-microphone\nTerminal=false\nCategories=Utility;Accessibility;\n' "$exec_path"
} > "$applications/just-talk.desktop"
printf 'Installed Just Talk. Open it from the applications menu or run:\n  %q\n' "$bin"
