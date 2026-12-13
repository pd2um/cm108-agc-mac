#!/bin/sh
# Install or remove cm108-agc for the present macOS user. Called by "make install" and
# "make uninstall". Needs no administrator rights.
set -eu
label=cm108-agc
folder="$HOME/Library/Application Support/cm108-agc"
plist="$HOME/Library/LaunchAgents/$label.plist"
log="$HOME/Library/Logs/cm108-agc.log"

[ "$(uname)" = Darwin ] || { echo "macOS only" >&2; exit 1; }
cd "$(dirname "$0")"

if [ "${1:-}" = --remove ]; then
    launchctl bootout "gui/$(id -u)/$label" 2>/dev/null || true
    rm -f "$plist" "$folder/cm108-agc"
    rmdir "$folder" 2>/dev/null || true
    echo "removed; the log stays in $log"
    exit 0
fi

./cm108-agc --once || {
    echo "not installed: connect the sound device and try again" >&2
    exit 1
}
mkdir -p "$folder" "$(dirname "$plist")" "$(dirname "$log")"
launchctl bootout "gui/$(id -u)/$label" 2>/dev/null || true
cp cm108-agc "$folder/cm108-agc"
cat > "$plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key><string>$label</string>
    <key>ProgramArguments</key><array><string>$folder/cm108-agc</string></array>
    <key>RunAtLoad</key><true/>
    <key>KeepAlive</key><true/>
    <key>ProcessType</key><string>Background</string>
    <key>StandardOutPath</key><string>$log</string>
    <key>StandardErrorPath</key><string>$log</string>
</dict>
</plist>
PLIST
plutil -lint "$plist"
sleep 1
launchctl bootstrap "gui/$(id -u)" "$plist"
sleep 2
launchctl print "gui/$(id -u)/$label" | grep -E 'state =|pid ='
echo "installed; log: $log"
