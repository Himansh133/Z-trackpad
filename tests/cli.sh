#!/bin/sh
set -eu
app=$1
"$app" --help | grep 'Usage: trackpad'
"$app" --version | grep -E '^trackpad [0-9]+\.[0-9]+\.[0-9]+$'
report=$(XDG_CURRENT_DESKTOP=GNOME XDG_SESSION_TYPE=wayland "$app" doctor)
for field in 'Desktop: GNOME' 'Session: wayland' 'Audio utility:' 'Backlight devices:'; do
    echo "$report" | grep -F "$field"
done
env -i "$app" doctor | grep 'Session: unknown'
env -i "$app" doctor | grep 'Audio utility: wpctl not found'
for args in 'unknown' 'doctor extra'; do
    code=0
    "$app" $args || code=$?
    test "$code" = 2
done
echo "$report" | grep '^Touchpads:'
"$app" observe --demo | grep "Contacts: 2"
counts=$("$app" observe --demo | awk '/^Contacts:/ {print $2}' | paste -sd, -)
test "$counts" = "0,1,2,1,0"
code=0
"$app" observe /dev/input/event4 || code=$?
test "$code" = 1
for args in "handoff" "handoff ID" "handoff --backup-mouse"; do
    code=0
    "$app" $args || code=$?
    test "$code" = 2
done
