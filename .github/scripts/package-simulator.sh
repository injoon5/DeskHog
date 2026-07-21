#!/usr/bin/env bash
#
# Package the built DeskHog emulator into a self-contained, downloadable folder.
# Lays the runtime assets (fonts, insight fixtures, web portal) next to the
# binary so it resolves them from the executable's own directory — the app runs
# from anywhere, including a Finder double-click.
#
# Usage: package-simulator.sh <platform-label>   e.g. macos-arm64 | linux-x64
set -euo pipefail

PLATFORM="${1:?usage: package-simulator.sh <platform-label>}"
NAME="DeskHog-Simulator-${PLATFORM}"
BIN="emulator/build/deskhog-emu"

[ -f "$BIN" ] || { echo "error: $BIN not found — build first" >&2; exit 1; }

rm -rf "$NAME" "$NAME.zip" "$NAME.tar.gz"
mkdir -p "$NAME/emulator/assets" "$NAME/emulator/fixtures" "$NAME/html"
cp "$BIN" "$NAME/"
cp -R emulator/assets/fonts "$NAME/emulator/assets/"
cp emulator/fixtures/*.json "$NAME/emulator/fixtures/"
cp html/portal.* "$NAME/html/"

case "$PLATFORM" in
  macos*)
    # Copy the SDL2 / SDL2_ttf dylibs into ./libs and rewrite the load paths so
    # the app needs no Homebrew install on the user's machine.
    mkdir -p "$NAME/libs"
    dylibbundler -od -b -x "$NAME/deskhog-emu" -d "$NAME/libs" -p "@executable_path/libs"
    RUNTIME_NOTE="No dependencies needed — SDL2 is bundled in ./libs.

macOS quarantines unsigned downloaded apps. If it refuses to open, run once:
  xattr -dr com.apple.quarantine \"$NAME\"
then double-click deskhog-emu (or run ./deskhog-emu in Terminal)."
    ARCHIVE="$NAME.zip"
    ;;
  linux*)
    RUNTIME_NOTE="Requires SDL2, SDL2_ttf and libcurl at runtime:
  Debian/Ubuntu:  sudo apt install libsdl2-2.0-0 libsdl2-ttf-2.0-0 libcurl4
  Fedora:         sudo dnf install SDL2 SDL2_ttf libcurl"
    ARCHIVE="$NAME.tar.gz"
    ;;
  *)
    RUNTIME_NOTE="Install SDL2, SDL2_ttf and libcurl for your platform."
    ARCHIVE="$NAME.tar.gz"
    ;;
esac

cat > "$NAME/RUN.txt" <<EOF
DeskHog Firmware Simulator — ${PLATFORM}
========================================

Double-click deskhog-emu, or run it from a terminal:

  ./deskhog-emu

It finds its fonts, insight fixtures and web portal next to the binary, so you
can move this whole folder anywhere. Keep the folder contents together.

${RUNTIME_NOTE}

Web portal (add / reorder cards) starts at http://127.0.0.1:8080
Controls:
  Up / Down .... arrow keys or W / S
  Center ....... Space or Enter
  F ............ focus mode (screen only)
  I ............ show / hide the debug drawer
  O ............ open the web portal
  Esc .......... quit
EOF

case "$ARCHIVE" in
  *.zip)    zip -r -y "$ARCHIVE" "$NAME" >/dev/null ;;
  *.tar.gz) tar czf "$ARCHIVE" "$NAME" ;;
esac

echo "Built $ARCHIVE"
if [ -n "${GITHUB_OUTPUT:-}" ]; then
  echo "archive=$ARCHIVE" >> "$GITHUB_OUTPUT"
fi
