# Trackpad

[10-step implementation plan](docs/superpowers/plans/2026-12-26-trackpad.md) · [Feature requirements](feature.md)

Steps 1 and 2 provide a C++20 command-line tool and background service for Ubuntu 24.04. Controls are disabled. The service waits for management commands and never opens an input device. There is no window or tray icon.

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

Edit [the CLI](src/main.cpp) or [the service](src/service.cpp). Stop any running copy, then rebuild and run both CTest suites.

```sh
./check.sh
./build/trackpad
```

The script needs GCC with C++20 support, Make and CMake 3.20 or later. On this computer it can use the local CMake copy in build/tools. A fresh checkout or removal of that directory requires CMake on PATH. Tests use their own temporary runtime directory. They do not stop your normal service.

## When can I try trackpad controls?

Step 3 will identify hardware. Step 4 will observe input passively. Steps 5 and 6 cover overload recovery and safe switching. Step 7 adds configurable actions. The first planned physical shortcuts are edge and corner controls in step 8, followed by drawing in step 9. Step 10 checks performance and packages the release.
