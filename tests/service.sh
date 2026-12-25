#!/bin/sh
set -eu
app=$1
runtime=$(mktemp -d)
export XDG_RUNTIME_DIR=$runtime
cleanup() {
    "$app" stop >/dev/null 2>&1 || true
    rm -f "$runtime/a" "$runtime/b" "$runtime/trackpad.lock" "$runtime/trackpad.sock"
    rmdir "$runtime"
}
trap cleanup EXIT
expect_exit() {
    expected=$1
    shift
    result=0
    "$@" || result=$?
    test "$result" = "$expected"
}
expect_exit 3 "$app" status
expect_exit 1 env -u XDG_RUNTIME_DIR "$app"
chmod 755 "$runtime"
expect_exit 1 "$app"
chmod 700 "$runtime"
sh -c '"$1"' _ "$app" >"$runtime/a" &
a=$!
sh -c '"$1"' _ "$app" >"$runtime/b" &
b=$!
wait "$a"
wait "$b"
test "$(grep -h '^Started' "$runtime/a" "$runtime/b" | wc -l)" = 1
status=$("$app" status)
echo "$status" | grep 'controls disabled'
pid=$(echo "$status" | sed -n 's/^Running (PID \([0-9]*\)).*/\1/p')
test "$pid" -gt 1
"$app" | grep 'Already running'
test "$status" = "$("$app" status)"
kill -KILL "$pid"
for i in $(seq 1 50); do
    if ! "$app" status; then break; fi
    sleep 0.02
done
expect_exit 3 "$app" status
"$app" | grep '^Started'
test "$status" != "$("$app" status)"
"$app" stop | grep 'Stopped'
expect_exit 3 "$app" status
"$app" stop
"$app"
"$app" stop
# Closing the launching terminal must not leave unrelated files open.
"$app" 9<"$0"
pid=$("$app" status | sed -n 's/^Running (PID \([0-9]*\)).*/\1/p')
test ! -e "/proc/$pid/fd/9"
"$app" stop
"$app" 0<&-
"$app" status
"$app" stop
# A short-lived lock holder may exit before it creates a listening socket.
flock "$runtime/trackpad.lock" sh -c ': > "$XDG_RUNTIME_DIR/b"; sleep 0.15' &
holder=$!
while [ ! -e "$runtime/b" ] || [ -s "$runtime/b" ]; do sleep 0.005; done
"$app" | grep '^Started'
wait "$holder"
"$app" stop
