#!/bin/bash
# Avvia il bridge seriale -> MIDI virtuale creando il venv se non esiste.
set -e
cd "$(dirname "$0")"

if [ ! -x .venv/bin/python ]; then
  echo "Creo il venv con pyserial e python-rtmidi..."
  python3 -m venv .venv
  .venv/bin/pip -q install --upgrade pip >/dev/null
  .venv/bin/pip -q install -r requirements.txt
fi

exec .venv/bin/python bridge.py
