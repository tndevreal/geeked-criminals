#!/usr/bin/env bash
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TARGET="$DIR/launch.sh"
NAME="${1:-Geeked Criminals}"
[ -f "$TARGET" ] || { echo "Error: launch.sh not found" >&2; exit 1; }
chmod +x "$TARGET"
if command -v xdg-user-dir >/dev/null 2>&1; then
  DESK="$(xdg-user-dir DESKTOP 2>/dev/null || echo "$HOME/Desktop")"
else
  DESK="$HOME/Desktop"
fi
mkdir -p "$DESK" "$HOME/.local/share/applications"
ENTRY="[Desktop Entry]
Version=1.0
Type=Application
Terminal=false
Name=$NAME
Comment=Launch $NAME
Exec=bash \"$TARGET\"
Path=$DIR
Icon=application-x-executable
Categories=Utility;
StartupNotify=true"
KEY="$(printf '%s' "$NAME" | tr ' /' '__')"
echo "$ENTRY" > "$HOME/.local/share/applications/$KEY.desktop"
echo "$ENTRY" > "$DESK/$KEY.desktop"
chmod +x "$DESK/$KEY.desktop" 2>/dev/null || true
command -v gio >/dev/null 2>&1 && gio set "$DESK/$KEY.desktop" metadata::trusted true 2>/dev/null || true
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$HOME/.local/share/applications" 2>/dev/null || true
echo "Shortcut created for $NAME"
