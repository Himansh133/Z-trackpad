# Trackpad controls on Ubuntu

Use the built-in touchpad or a connected Apple Magic Trackpad to open apps and adjust settings. Native pointing, clicking, scrolling and battery life take priority over every shortcut. This document describes requirements for a future C++20 service. The bindings and numerical targets are proposals.

## Startup and footprint

Ship a prebuilt C++20 executable for the target Ubuntu architecture in a separate release directory. The source tree already has a Python directory named `trackpad`. The release should work as follows.

1. Extract the release and run `./trackpad` as the desktop user. Load built-in defaults, check runtime libraries and device access, then start the service. No compiler, Python, manual config file or open settings window should be required.
2. If a one-time permission setup is needed, explain the minimal device-specific step and exit without taking control. Never require the entire application to run as root.
3. Report readiness, prevent duplicate instances and provide `./trackpad stop` to release the device and exit. After an overload shutdown, the same launch command explicitly restarts the service.

Keep the stripped executable and default configuration below 2 MiB on disk as an initial target. Count any bundled libraries separately and report the full extracted size. Keep build tools, object files and debug symbols out of the release. Bound diagnostics and never write a continuous input trace to disk.

On the development laptop, a temporary stripped C++20 probe linked to the installed libevdev and libudev libraries used 14,568 bytes on disk. With a 64 KiB buffer and a blocking wait it measured 3,520 KiB RSS and 425 KiB PSS. It did no device processing. Measure the finished service and supervisor together at idle and under load before claiming the budget is met.

## Passive observation and automatic shutdown

**Normal mode.** Linux delivers input directly through libinput to GNOME. A passive observer can read events independently. Never grab, buffer or replay ordinary pointer movement. If the observer exits, the desktop continues using the same physical device. No Bluetooth reconnection or switch to another trackpad is required.

**Zone controls.** The exclusive handoff trial disrupted native input on the ASUS touchpad. Never take exclusive control, including during tests. Preview the detected action on lift and keep GNOME input active. In confirmation mode close the reader before prompting for explicit approval. Native taps may still click the focused application. Live sliders use the left edge for brightness and the right edge for volume. Apply at most five percentage points per movement step. Run desktop commands in a separate worker and show measured levels without taking focus.

**Overload.** Shut down enhancements automatically when the service cannot keep up. Measure input event age using a common monotonic clock and monitor progress of the input loop. As an initial test threshold, trip on three successive input frames more than 25 ms late. Treat a lost event stream (`SYN_DROPPED`) or a device error as an immediate fault. High CPU utilization alone can occur while input is still responsive.

**Recovery sequence**

1. Discard pending work, close the reader and exit on input loss, session changes or sustained lag.
2. Leave observation off until a manual restart. The independent watchdog is exercised with simulated processes only. A stalled observer must never block native pointer input.

### Resource targets and release checks

- Use blocking event waits, bounded buffers and an on-demand settings UI. Aim for under 10 MiB total background RSS, under 0.1% idle CPU and no periodic idle wakeups.
- Compare service off and on under identical idle, pointing and heavy CPU workloads. Record memory, wakeups, battery discharge and median and p99 cursor latency. Require no measurable ordinary pointer regression beyond baseline variation.
- With a backup mouse available, simulate late frames, queue overflow, a stopped observer and a crash. Verify that the next fresh touch moves the pointer, clicks and scrolls normally with no delayed action, stuck button or automatic restart. Measure time from fault to recovery.
- Repeat after suspend, session lock and device disconnect. Test the built-in pad and Apple Magic Trackpad separately, including Bluetooth reconnect. Only the built-in device was detected during inspection.

## Gesture map

| Gesture | Proposed action | Guard against accidental activation |
| --- | --- | --- |
| Rest three fingers briefly in the center, then draw a single letter | C opens Claude, G opens ChatGPT, S opens Spotify, V opens VS Code | Recognize once on lift. Ignore straight swipes and ambiguous shapes. |
| Slide one finger vertically along the right or left edge | Right changes volume, left changes screen brightness | Start inside the edge, outside corners. Require deliberate vertical travel. |
| Double-tap a corner | Top left opens Claude, top right opens ChatGPT, bottom left toggles mute, bottom right toggles playback | Both taps must land in the same corner with little movement. |
| Tap the top strip between corners | Optional configurable app launchers or media controls | Keep disabled until taps can be consumed without clicking the focused app. |

Use installed desktop entries or configured web URLs. Opening an assistant is separate from checking usage limits or reading account data. No AI credentials are needed for launching.

## What this laptop exposes

Ubuntu 24.04, GNOME Shell 46 on Wayland. The ASUP1303:00 093A:3003 touchpad advertises multitouch slots, tracking IDs and absolute X/Y coordinates. These let a reader follow contacts across frames. The capability bits alone do not prove three reliable simultaneous positions. Measure slot count, coordinate ranges, resolution and edge tracking on the device before choosing zone sizes. Discover it through udev because the current event4 number can change.

Access to the touchpad event node can expire on device recreation. Limit access to the identified touchpad. Avoid broad input group membership, which could expose keyboards. Keep app launching and desktop actions in the active user session. Stop on lock or session switch and discard unfinished gestures.

## The main tradeoff

GNOME uses three fingers horizontally to change workspaces and vertically to open Overview. The first part of a C can look like a workspace swipe. By the time the curve is clear, GNOME may already have moved. A second reader of raw events cannot undo that. Likewise, an edge slide can move the pointer, and with tap-to-click enabled the first corner tap can click a link before the second tap arrives.

| Approach | What it buys | Cost |
| --- | --- | --- |
| Focused drawing window | Test letter recognition using one finger and ordinary pointer motion with no special permissions | Requires opening the window. Cannot validate physical edges or global three-finger input. |
| Read-only touchpad observer | Preserve the native pointer path in normal mode | Needs scoped device access. GNOME still receives the gestures. |

For the keyboard-free version, try a stationary three-finger hold of about 250 ms before drawing. An immediate swipe belongs to GNOME. A hold only signals intent. It does not suppress GNOME by itself. If the delay feels awkward, a shortcut that opens a one-finger drawing window is the simplest fallback. It avoids reading keyboard events or taking over the touchpad.

## First experiment

1. In a read-only test with actions disabled, confirm three independent contacts. Track the same three IDs and average their positions once per SYN_REPORT. Stop sampling at the first lift to avoid a jump in the average. Wait for all fingers to lift before accepting another attempt. Cancel on a fourth contact, replaced ID or lost events.
2. Start with C and V. Save a few personal examples, resample each path at equal distances, center it and scale uniformly. Preserve orientation. Reject tiny paths, straight lines, poor matches and close ties. Add S and G later. A G without a clear inward stroke is easy to confuse with C.
3. Test ten fresh attempts per letter and at least 30 ordinary swipes, scrolls and pinches. Aim for nine correct matches per ten and zero false matches in that sample. Record GNOME side effects separately. A good match with a workspace change still fails the interaction test.

## Before enabling global controls

Verify the shutdown checks in passive preview. Check dragging, palm rejection, typing, two-finger scrolling and fast workspace swipes. Do not suppress native clicks.

Use the installed wpctl for bounded volume steps. The laptop exposes intel_backlight. Verify session brightness control before enabling the left slider and keep a nonzero minimum. Treat haptic feedback as optional until hardware support is confirmed.

## Technical references

- [libevdev device grabs](https://www.freedesktop.org/software/libevdev/doc/latest/group__init.html)
- [Linux input event codes and queue overflow](https://docs.kernel.org/input/event-codes.html)
- [GNOME touchpad gestures](https://help.gnome.org/gnome-help/touchscreen-gestures.html)
- [Linux multitouch slots and tracking IDs](https://docs.kernel.org/input/multi-touch-protocol.html)
- [libinput gesture recognition and ambiguity](https://wayland.freedesktop.org/libinput/doc/latest/gestures.html)
- [Linux virtual input devices](https://docs.kernel.org/input/uinput.html)
