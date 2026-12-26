#!/bin/sh
set -eu
app=$1
# Reject the old commands even when given a device argument. Never pass real hardware.
for cmd in handoff zones; do
    rc=0
    "$app" "$cmd" --backup-mouse nonexistent || rc=$?
    test "$rc" = 2
done
"$app" --help | grep -F 'zones --preview'
symbols=$(nm -D "$app")
if echo "$symbols" | grep -E 'libevdev_grab| U ioctl(@|$)|libevdev_uinput'; then
    echo 'Unexpected device control API in trackpad executable' >&2
    exit 1
fi
output=$("$app" zones --preview nonexistent 2>&1) && exit 1
if echo "$output" | grep -F 'Preview only'; then exit 1; fi
"$app" --help | grep -F "zones --volume"
"$app" --help | grep -F "zones --brightness"
"$app" --help | grep -F "zones --sliders"
"$app" --help | grep -F "hud-demo"
