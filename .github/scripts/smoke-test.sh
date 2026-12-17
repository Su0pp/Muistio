#!/bin/sh
# Starts Muistio without a display for a few seconds and fails if it
# crashes, quits early or prints any QML error or warning.
set -u

bin=${1:-build/muistio}
log=$(mktemp)
home=$(mktemp -d)

HOME="$home" QT_QPA_PLATFORM=offscreen timeout 10 "$bin" >"$log" 2>&1
status=$?
cat "$log"

if [ "$status" -ne 124 ]; then
    echo "::error::Muistio exited early with status $status"
    exit 1
fi
if grep -q "qrc:/" "$log"; then
    echo "::error::QML errors or warnings while starting"
    exit 1
fi
echo "Muistio started cleanly."
