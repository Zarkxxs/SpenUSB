# SpenUSB experimental testing guide

Windows x64 and Linux x86-64. Only the SM-X510 has been tested on physical hardware, using Windows. Linux is a cross-built test release. Other Samsung devices are candidates, not verified models.

## Before connecting

Use current [Android SDK Platform Tools](https://developer.android.com/tools/releases/platform-tools) on PATH and a USB data cable. Enable USB debugging and authorize your own computer. Connect one Samsung device. Keep the display awake on a static blank page. Both Android and the computer may respond to the stylus. The optional outline opens a local browser tab. No screen capture, APK or root on Android.

## Tablet display

The display starts **Off** each launch. Choose **Active outline**, connect, then tap the tablet page once with a finger to enter fullscreen. Exit fullscreen with Android Back. Mirror is a disabled placeholder. No desktop capture or video is sent.

The black page shows the applied rectangle and its center cross. Gaming is mint and Writing is violet. Use **Save and apply** or switch profiles to update it. An offset active area maps its own cross to the monitor center. Choose **Center** to put the cross at the physical tablet center.

Select the matching rotation manually before playing. On a portrait-native tablet like the SM-X510, use 0 or 180 degrees for portrait, 90 or 270 for landscape. If both axes are reversed, use the other angle in the same orientation. The guide checks screen shape and prompts for rotation if needed. It cannot distinguish upside-down placement. Match the orientation displayed by the OS, disable split screen and avoid floating browser windows. Rotation does not automatically change your profile.

The desktop serves a read-only page on an ephemeral loopback port with a random path, using ADB reverse on the selected USB transport. The page receives only normalized area geometry, aspect and mode on a separate event stream. It requests a temporary screen wake lock in fullscreen when supported. Android/browser history may retain the local address. No tablet settings are written. If fullscreen is unavailable, use a browser supporting the Fullscreen API. If the guide closes or loses connection, toggle Off then Active outline. Off and disconnect stop the listener and request removal of the owned mapping. After an abrupt exit, disconnect and reconnect the USB cable. Close the browser tab manually if it remains open.

## Windows

Extract the complete Windows ZIP and open SpenUSB.exe. Close older instances first. The app probes once at launch. If you plug in a different tablet, press Test to load its settings before editing. Connect also rechecks the hardware. Disconnect before changing USB devices. Ctrl+Alt+F12 stops output, or use the fallback shown by the app.

## Linux

Use a desktop session with Python 3.9+, Tk (python3-tk on Debian/Ubuntu), a modern adb executable and USB access for your user. Tk requires an X11 display or XWayland. The AppImage bundles the native C++ engine and the UI script. Python, Tk, ADB and desktop services are host dependencies.

~~~sh
chmod +x SpenUSB-experimental-x86_64.AppImage
./SpenUSB-experimental-x86_64.AppImage
~~~

If FUSE mounting is unavailable, try the AppImage runtime's --appimage-extract-and-run option. If launching from your file manager fails, run from a terminal to see missing dependencies.

Start with **Test USB**, then **Measure only**. These tests do not need Linux virtual input access. Interactive input requires an existing, authorized, writable /dev/uinput. This build does not configure device permissions. Do not run the app as root or make the node world-writable. If access is unavailable use measurement mode and report that result. The app does not need to read host input devices.

Gaming creates an absolute mouse, Writing a pressure-sensitive pen using [Linux uinput](https://docs.kernel.org/input/uinput.html). Device recognition and mapping depend on your compositor, libinput and application. Separate monitor selection, global hotkeys and Windows timing CSV are not implemented on Linux. The desktop handles mapping to displays. The aspect lock uses the desktop dimensions. Escape stops and Ctrl+M switches while the window has focus. Switching modes recreates the virtual device and may briefly interrupt output. Start with tip clicks disabled. Save changes before closing. Linux profiles live under the XDG config directory or ~/.config/SpenUSB.

## Safe compatibility test

1. Start disconnected. Select Test or Test USB. Check that your tablet is recognized. A probe alone will show "Reports received: no".
2. Select Measure only and connect. Hover in circles for ten seconds, draw on an empty page, vary pressure and lift away. Disconnect. Check the compatibility report for "Reports received: yes".
3. If that passed, switch to live input in an empty workspace. Check all four corners and adjust rotation. Try a short line in a blank drawing document. Lift before switching profiles. Confirm that disconnect releases contact.
4. Save separate areas, restart and verify that the right tablet and settings return. A change in the device's ADB serial creates a new profile pair.
5. Choose **Share report** after disconnecting. Review the text. Confirmation puts the report on your clipboard and opens [GitHub issues](https://github.com/Zarkxxs/sPentoWin/issues). Paste into a new issue yourself. Add the host OS, which test failed and what you observed, only if comfortable. Keep the Linux app open until you paste. No automatic issue submission.

## Privacy and support limits

The shared diagnostic is an allowlisted summary of the result category, a recognized Samsung product code, axis and pressure spans, advertised capabilities, event size, dimension source and whether any reports arrived. It omits serial, profile hash, local paths, USB IDs, app names, raw commands and errors, timestamps, pen coordinates and strokes. A model code still reveals the device family. Clipboard managers and GitHub may retain what you choose to share. Do not attach private CSVs, screenshots, profile files, raw input dumps or full adb devices output.

ADB serials are used in memory to select the USB transport and compute a local profile directory key (first 128 bits of SHA-256). This key is pseudonymous, stays local and is excluded from the report. The app enumerates capabilities and streams only the selected dedicated pen node. It rejects ambiguous pen nodes, multitouch combinations, missing pressure or tool signals, unverifiable reader layout and unreadable nodes. Detection depends on standard getevent labels and Android shell utilities. Passing a readability check does not establish that reports actually flow.

Dimensions use the SM-X510 reference, axis resolution when plausible, then physical display DPI when available. If that fails the area editor uses percentages. Size estimates and tilt accuracy on other devices are uncalibrated. The app supports little-endian 16-byte and 24-byte evdev records based on the Android cat executable class. Only 24-byte records have been physically verified.
