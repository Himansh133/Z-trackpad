# Trackpad

[10-step implementation plan](docs/superpowers/plans/2026-12-26-trackpad.md) · [Feature requirements](feature.md)

Steps 1–8 provide a C++20 command-line tool and background service for Ubuntu 24.04. Background controls are disabled. The foreground zone trial is opt-in. The service waits for management commands and never opens an input device. There is no window or tray icon.

## Try it on your computer

From this project directory, run these commands as your regular desktop user.

```sh
./build/trackpad doctor
./build/trackpad
./build/trackpad status
./build/trackpad
./build/trackpad stop
```

The first command reports desktop, session, audio utility and backlight devices. Starting prints a PID. Close the terminal if you like, open another in this directory and run the status command. Search for that PID in System Monitor. A second launch should report “Already running” with the same PID. After stopping, status prints “Stopped” and returns exit code 3.

The service uses a private socket and lock in your session's XDG_RUNTIME_DIR. A small lock file can remain after exit. No login startup or system service is installed.

## Change and test

Edit [the CLI](src/main.cpp) or [the service](src/service.cpp). Stop any running copy, then rebuild and run all CTest suites.

```sh
./check.sh
./build/trackpad
```

The script needs GCC with C++20 support, Make, libudev-dev, libevdev-dev, libsystemd-dev, libtomlplusplus-dev and CMake 3.20 or later. On this computer it can use the local CMake copy and headers in build/tools. A fresh checkout or removal of that directory requires CMake on PATH. Tests use their own temporary runtime directory. They do not stop your normal service.

## When can I try trackpad controls?

Use the zone demo below to preview your mappings. Drawing is planned for step 9. Step 10 checks performance and packages the release.

## Detect hardware and check access

Run `./build/trackpad doctor` after connecting or reconnecting a device. It reads udev metadata without opening input streams. The ID uses vendor, product and device identity or port path. Moving ports can change it. Event numbers are temporary. With multiple touchpads, use a unique ID. Identical IDs are rejected.

If access is denied, an administrator can grant a temporary read-only ACL to your account for just the verified touchpad. In a terminal, set `node` to the current touchpad path from doctor and confirm the device name and touchpad tag immediately before granting access. Skip this on shared systems where broader session access is a concern.

```sh
node=/dev/input/event4  # example only, check doctor first
cat "/sys/class/input/${node##*/}/device/name"
udevadm info -q property "$node" | grep '^ID_INPUT_TOUCHPAD=1$' &&
    sudo setfacl -m "u:$USER:r--" "$node"
```

For a new ACL, undo with `sudo setfacl -x "u:$USER" "$node"` after confirming the same device. This grant can outlast a session until revoked or the node is recreated. Avoid running the utility as root or granting the entire input group. The application never changes permissions.

## Observe contacts in the terminal

The foreground observer runs independently of the background service. Start with the synthetic example, which needs no permissions. Then check the device and, if readable, try live mode.

```sh
./build/trackpad observe --demo
./build/trackpad doctor
./build/trackpad observe
```

If more than one pad is present, use `./build/trackpad observe 'ID'` with the exact ID from doctor. Touch with one finger, add a second, then lift both. Expect contact counts of 1, 2 and 0. Button states are ordered left, middle, right. Output only changes when a count or button changes. Coordinates stay in memory. No clicks or gestures are generated or suppressed.

Press Ctrl+C to exit. The observer uses a read-only file descriptor, waits for input and logind notifications, and exits on lock, session deactivation, sleep, stream loss or disconnect. Start it again after unlocking or reconnecting. A regular desktop session with logind is required.

For hardware validation, compare pointer movement and scrolling with the observer off and on. Confirm a session lock ends the observer. For latency, use identical high-speed video trials timing first physical movement to cursor movement in each mode. Compare median and p99 across repeated trials. A synthetic demo cannot establish hardware latency.

## Check overload recovery

Run `./check.sh` to rebuild, then `./build/test_safety` to see the watchdog test and measured shutdown time. It creates disposable test processes and never opens an input device.

Live `observe` compares each complete frame with the monotonic clock. Three consecutive frames over 25 ms late end observation. A timely frame resets the count. Stream loss or disconnect ends observation immediately. Restart explicitly with `./build/trackpad observe`. The independent management service stays idle and holds no touchpad handle.

The 250 ms watchdog supervises the handoff trial and simulated owners. The test checks that an idle loop can report progress without finger movement and that a frozen process is terminated and reaped. Ordinary observation adds no watchdog timer. Scheduling delays can extend the measured timeout.

## Test a short handoff

Use a backup mouse and save your work first. With an unlocked local desktop, run `./build/trackpad handoff --backup-mouse 'ID'` using the exact ID from doctor. The flag confirms you have a backup mouse. It does not detect one. Lift all fingers and release all buttons before pressing Enter.

The supervised test temporarily blocks touchpad input for about two seconds. It never replays events or triggers actions. Ctrl+C cancels. Once it ends, lift your fingers, then try a fresh pointer movement, click and scroll. Do not enable controls on a device that fails any check. Neither the service nor the observer grabs devices.

## Configure and preview actions

Copy [config.example.toml](config.example.toml) to `~/.config/trackpad/config.toml` if you want overrides. An absolute XDG_CONFIG_HOME replaces ~/.config. Changes apply on the next invocation. Unknown keys, invalid bindings and step sizes outside 1–20 are rejected.

```sh
./build/trackpad action top_left
./build/trackpad action volume-down
./build/trackpad action volume-down --run
```

Only the last command changes volume. The step is a percentage. Volume uses wpctl with a 100% cap. Brightness uses GNOME's power service with a 1% minimum. Supported bindings are `volume-up`, `volume-down`, `brightness-up`, `brightness-down`, `mute`, `play-pause`, `previous`, `next`, an HTTPS URL, `desktop:code.desktop` or another installed desktop ID, and `off`. Media controls require playerctl. Desktop and web launchers use gtk-launch and gio. No shell commands are accepted.

## Try the zones

Run `./build/trackpad zones --demo` for a synthetic preview that reads your configuration. It never opens an input device, changes settings or launches a program.

| Area | Gesture | Default |
| --- | --- | --- |
| Left and right edges | Start in the outer 8%, move vertically by at least 10% of pad height, then lift | Brightness on left, volume on right |
| Top corners | Double-tap one corner | Claude on left, ChatGPT on right |
| Bottom corners | Double-tap one corner | Mute on left, play/pause on right |
| Top strip | Tap a third of the strip between corners | Previous, play/pause, next. Disabled unless top_enabled is true |

Corners reserve the outer 12% of both axes. Each tap lasts at most 200 ms with at most 300 ms between taps. Slides apply one configured step per 10% of vertical travel, capped at 20 percentage points per gesture. Keep inside the same region until lift. Clicks, extra fingers and hardware-reported palms cancel recognition. Hardware without palm reporting can still mistake a palm for a finger.

### Optional supervised device trial

Use a backup mouse and an empty, harmless window to check click suppression. Review your mappings first. With touchpad read access and all contacts lifted, run `./build/trackpad zones --backup-mouse 'ID'` from an interactive terminal. Use the exact ID from doctor.

1. During the two-second handoff test, check that a tap produces no click in the focused window. Lift and check that ordinary pointing, clicking and scrolling work after release.
2. Cancel if any check fails. Otherwise return to the terminal and type `VERIFIED` with your hands off the touchpad. No verification is saved.
3. The selected pad is reserved for one gesture for up to five seconds. All other touches on that pad are suppressed during this window. Ctrl+C cancels. The program releases the device before running the selected action. After a timeout, lift and retouch.

This trial can change settings or open a real app. It does not enable permanent shortcuts. Live device recovery and click suppression remain unverified on the development laptop.
