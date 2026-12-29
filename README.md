# Trackpad

[10-step implementation plan](docs/superpowers/plans/2026-12-26-trackpad.md) · [Feature requirements](feature.md)

Steps 1–8 provide a C++20 command-line tool and background service for Ubuntu 24.04. Background controls are disabled. Version 0.2.0 uses passive input throughout. Rebuild older copies before testing. The service waits for management commands and never opens an input device. There is no window or tray icon.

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

The script needs GCC with C++20 support, Make, libudev-dev, libevdev-dev, libsystemd-dev, libtomlplusplus-dev, libcairo2-dev, libx11-dev, libxext-dev, libxrandr-dev and CMake 3.20 or later. On this computer it can use the local CMake copy and headers in build/tools. A fresh checkout or removal of that directory requires CMake on PATH. Tests use their own temporary runtime directory. They do not stop your normal service.

## When can I try trackpad controls?

Run `./build/trackpad zones --preview` for detection only. Run `./build/trackpad zones --sliders` to adjust brightness and volume while sliding. Press Ctrl+C to stop. Drawing is planned for step 9. Step 10 checks performance and packages the release.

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

The 250 ms supervisor test uses simulated processes only. A previous trial took exclusive ownership and the pointer stopped working even after the process exited. Closing an input descriptor could not prove GNOME had recovered. Version 0.2.0 removes both exclusive commands.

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
| Left and right edges | Start in the outer 12%, move vertically by at least 10% of pad height, then lift | Brightness on left, volume on right |
| Top corners | Double-tap one corner | Claude on left, ChatGPT on right |
| Bottom corners | Double-tap one corner | Mute on left, play/pause on right |
| Top strip | Tap a third of the strip between corners | Previous, play/pause, next. Disabled unless top_enabled is true |

Corners reserve the outer 12% of both axes. Each tap lasts at most 200 ms with at most 300 ms between taps. In preview and confirmation modes, slides apply one configured step per 10% of vertical travel, capped at 20 percentage points per gesture. After an edge start, the finger may drift up to 18% of pad width from the edge or finish in a corner. Clicks, extra fingers and hardware-reported palms cancel recognition. Hardware without palm reporting can still mistake a palm for a finger.

### Verify on your own laptop

1. Run `./build/trackpad --version` and check for 0.2.0 or later. Use `./build/trackpad doctor` to check read access. See the device-specific permission instructions above if needed.
2. Open an empty window. GNOME receives all normal clicks, taps, scrolling and cursor movement during preview. Keep the pointer away from links and buttons.
3. Run `./build/trackpad zones --preview`. You may append an exact device ID from doctor. There is no time limit. Check pointer movement, a harmless click and two-finger scrolling.
4. Start halfway down the outer right edge and slide up about one fifth of the pad height, staying near the edge. Lift. Look for `Preview: volume-up` or a hint about the missed gesture. The preview cannot change your volume.
5. Press Ctrl+C and check the pointer, clicking and scrolling again. If anything fails, stop testing and report what happened.

After these checks, `./build/trackpad zones --confirm` listens until the first match, closes the reader and shows the proposed action. Type `RUN` to apply it once. Enter or Ctrl+C cancels. Normal desktop input remains active throughout. The older handoff and backup-mouse commands are rejected.

### Live brightness and volume

```sh
./build/trackpad hud-demo
./build/trackpad zones --sliders
```

The first command previews two example readings without touching any settings. The second listens for both edges until Ctrl+C. To use only one side, run `./build/trackpad zones --brightness` or `./build/trackpad zones --volume`.

Start halfway up the left edge for brightness or the right edge for volume. Slide up to increase or down to decrease. Every 10% of pad height triggers a step during movement, capped at five percentage points per update. The value is read back from GNOME or WirePlumber. Brightness has a 1% minimum, volume can reach 0%, and both are capped at 100%. Native cursor movement remains active. Corner and top-strip actions are off in these modes.

The compact display shows an amber sun or blue speaker beside a slider. It uses Cairo and XWayland. It accepts no pointer input and does not request keyboard focus. If the display is unavailable, the worker tries a desktop notification. The terminal prints the exact percentage and change.

### Draw letters to launch apps

Run `./build/trackpad draw --preview` to practice. Hold three fingers still for about half
a second and lift them. When the terminal prints **Armed**, draw with one finger near
the center of the pad. Make the letter roughly a quarter of the pad height. Lift to
finish and read the result. Hold three fingers again before every new letter.

| Letter | Action |
|---|---|
| S | Open the Slack app if available, or open Slack in Google Chrome |
| C | Open ChatGPT in your default browser |
| T | Open GNOME Terminal. Draw the bar and stem in either order, lifting between them. For one continuous stroke, draw across the bar, back to its center, then down the stem. |

Run `./build/trackpad draw --run` when you want recognized letters to launch apps.
Both commands accept an optional device ID. Press Ctrl+C to stop. GNOME still
receives native input, so the pointer may move while you draw. The preview reports
matches and misses using fixed letter shapes. It keeps no training samples.
