#!/bin/bash
# Installa il bridge come servizio LaunchAgent di macOS: parte da solo a ogni
# login, si ricollega da solo alla scheda e non serve avviarlo a mano.
set -e
DIR="$(cd "$(dirname "$0")" && pwd)"
LABEL="com.daniele.pedale-midi"
PLIST="$HOME/Library/LaunchAgents/$LABEL.plist"

# 1. venv con le dipendenze
if [ ! -x "$DIR/.venv/bin/python" ]; then
  python3 -m venv "$DIR/.venv"
  "$DIR/.venv/bin/pip" -q install --upgrade pip >/dev/null
  "$DIR/.venv/bin/pip" -q install -r "$DIR/requirements.txt"
fi

# 2. plist del LaunchAgent
mkdir -p "$HOME/Library/LaunchAgents" "$HOME/Library/Logs"
cat > "$PLIST" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>Label</key><string>$LABEL</string>
  <key>ProgramArguments</key>
  <array>
    <string>$DIR/.venv/bin/python</string>
    <string>$DIR/bridge.py</string>
  </array>
  <key>RunAtLoad</key><true/>
  <key>KeepAlive</key><true/>
  <key>StandardOutPath</key><string>$HOME/Library/Logs/pedale-midi-bridge.log</string>
  <key>StandardErrorPath</key><string>$HOME/Library/Logs/pedale-midi-bridge.log</string>
</dict>
</plist>
EOF

# 3. (ri)carica il servizio
launchctl unload "$PLIST" 2>/dev/null || true
launchctl load -w "$PLIST"
echo "Bridge installato e avviato: $LABEL"
echo "Log: $HOME/Library/Logs/pedale-midi-bridge.log"
echo "Per rimuoverlo: launchctl unload -w \"$PLIST\" && rm \"$PLIST\""
