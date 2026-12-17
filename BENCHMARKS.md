# Hardware validation and development log · 15 December 2026

SM-X510 (gts9fewifi), Android 16, Linux 5.15.180-android13-3-32154196 aarch64, arm64-v8a. USB authorized with the installed ADB executable. SELinux enforcing, shell UID 2000 in input group. Sysfs input name denied. getevent -lp worked. Only sec_e-pen (event7 this boot) was streamed. ABS_X 0–14679, ABS_Y 0–23487, fuzz 4 on each, resolution unspecified. Pressure 0–4095, distance 0–255, both tilts ±63. Tool 320 and touch 330 transitions observed, peak pressure 2516. Barrel and rubber capabilities advertised, transitions unconfirmed.

## Acquisition and transport

Verified little-endian 24-byte records with signed 64-bit seconds and microseconds, unsigned 16-bit type and code and signed 32-bit value. Initial hover run had 2648 reports, median 2.776 ms. Contact run below spanned 20.207 kernel seconds including a 5.482 s pause. No SYN_DROPPED markers in valid streams. The marker count cannot prove zero upstream loss.

|Concurrent reader|Reports|Payload bytes|Payload KiB/s over report span|Host interval p95 ms|Paired arrival delta median / p95 ms|
|---|---:|---:|---:|---:|---:|
|exec-out cat|3771|319032|15.42|4.163|reference|
|getevent -t|3771|491841|23.77|4.199|+0.296 / +1.196|
|ARM64 helper stdout|3771|90504|4.37|4.204|+0.266 / +1.003|
|shell -T -n cat|invalid|320104|—|—|—|

Shell failed 24-byte validation twice, first run without -n. Cause unconfirmed. Helper emits timestamp and packed XY for each sync, omitting pressure and buttons. Matched 3771 helper timestamps exactly. Text uses a different clock, so matched 3416 reports by unique reference XY within 100 ms, approximate. Python perf_counter at pipe read completion includes reader scheduling, shared USB contention and any batching. These payload rates exclude protocol overhead. Reader order was fixed. Repeat with randomized order and isolated runs before generalizing. The compact helper saved bytes without a measured arrival advantage. Use persistent exec-out for now.

Power test with user-directed movement for 20 s returned zero bytes across all four readers, Dozing at both endpoints. Keep display awake. No brightness or timeout changes. Temporary helper removed. Minimum brightness, black webpage, native activity, forwarded sockets and VirtualTablet remain untested.

## Compiled x64 receiver

24 s measurement-only run with repeated lifts. 5362 syncs, 5342 in range. 238.948 Hz over first to last timestamp including lifts. The reciprocal of the median kernel interval is 360.23 Hz, an estimate of moving report cadence. This does not measure the internal sensor scan clock.

|Intervals in ms|Mean|SD|Median|p95|p99|Max|
|---|---:|---:|---:|---:|---:|---:|
|Kernel all|4.185|34.237|2.776|2.886|3.048|1408.827|
|Kernel 0 < dt < 25 ms (5342)|2.786|0.487|2.776|2.882|3.001|13.272|
|Host QPC all|4.184|34.271|2.777|3.298|4.442|1409.801|

The active cutoff excludes long pauses and can also hide stalls. Host callback median 0.2 µs, p99 1.1 µs covers only counting and locking after decode with output disabled. No absolute clock alignment or injection benchmark. For physical latency film nib and monitor together at 1000 fps, count frames from contact to first visible ink for at least 50 trials, document refresh, scan position and camera quantization. Compare the same app, display and strokes.

## Engineering decisions

Release built with GCC 13.2 and CMake. CTest covers framing across all chunk sizes of a short sequence, state, invalid data, drop abort, discovery, pressure and mapping. No simulated hardware for benchmarks. Separate decoder, transforms and Windows output. One blocking reader sends synchronously with no extra queue. Hotkeys run on the message thread. Fail closed on overrun because cat cannot query EVIOCG state. Restart with pen lifted. No Android software required for normal use.

Design references include [Linux sync semantics](https://docs.kernel.org/input/event-codes.html), [mouse flags](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-mouseinput), [synthetic pen creation](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-createsyntheticpointerdevice), [injection](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-injectsyntheticpointerinput), [OpenTabletDriver](https://github.com/OpenTabletDriver/OpenTabletDriver) and [SpenWindows](https://github.com/Shinzef/SpenWindows). No project code copied. Mouse message coalescing flags cannot control game sampling. Virtual HID would add driver deployment and signing requirements and is deferred pending application testing.

## Desktop editor · 15 December 2026

Added native Win32 GUI with two persistent profiles and shared CLI transport, decoder and output. The GUI uses a separate blocking reader and synchronizes output changes with report processing. Tested SM-X510 discovery and profile switching with the USB session running in measurement mode. Verified disconnect with no pen movement. CTest checks oriented bounds at all four rotations, aspect fit, edge clamping, independent settings, round-trip serialization and malformed profiles. Existing latency measurements above are for the CLI only.

## Experimental capability detection · SM-X510, Windows

The measurement-only Windows receiver recorded 8587 reports, 8586 in range, 359.188 Hz over the first-to-last kernel span in a 24-second run. Kernel intervals in ms were median 2.777, p95 2.875, p99 2.955 and maximum 51.648. With the earlier 0 < dt < 25 ms filter the SD was 0.147 ms. Host intervals were median 2.779, p95 3.237, p99 3.714 and maximum 52.223 ms. Callback median was 0.2 microseconds with output off. This matches the approximate cadence observed before. Motion differed between trials. No end-to-end latency conclusion follows.

CPU-only comparison on the same Windows machine, GCC -O3, seven trials of 400 loops over the earlier 2648 physical hover samples. tests/replay.cpp reconstructs X, Y and SYN from old local coordinates, so event composition differs from the original wire data. No raw recordings distributed. Against the previous core.hpp the median decoder plus coordinate mapping cost was 17.84 ns per reconstructed report. With runtime ranges and the whole-record copy optimization it was 15.10 ns. This excludes scheduling, transport, GUI and injection.

The experimental GUI found SM-X510, displayed its capabilities in the report preview and migrated both settings without a content change. Preview canceled without sending. Alternate ranges, unknown sizes, nonzero minima, negative coordinates, 16-byte layout, invalid candidates, report filtering and identity separation were checked offline. No second physical model tested. The Linux engine was cross-built. Its AppImage payload was checked as a SquashFS archive. Linux USB, desktop and uinput remain unverified.

## Static outline and alignment

SM-X510 at 270 degrees with a 1920 x 1080 target. Eight center contacts during a local guide test mapped within three pixels per axis of the target center. No calibration offset was applied. These are computed mapping results without Windows input injection. They do not measure the cursor in a game, edge accuracy, or end-to-end latency. The display path has no per-pen-report work. Its performance impact was not benchmarked.

Windows source builds can run the manual test with cmake --build build --target center_check followed by build/center_check.exe. Close the main receiver first. The test uses the saved profile, opens a temporary browser guide, prints only center deltas, and stops after six or more contacts or 120 seconds. The automated outline_checks suite verifies invalid URL handling, initial page, geometry updates, disconnect and shutdown with an idle connection. After encountering a browser preconnection delay on real hardware, the final bounded-wait fix passed locally. It has not been retested on the tablet.

## Windows 125% scaling correction · 17 December 2026

Before the fix the global GUI session measured a 1536 by 864 desktop before DPI awareness was set. At 1920 by 1080, a requested point of (959, 540) landed at (1199, 675) through SendInput and (959, 540) through pen injection. The updated session reads virtual screen metrics when it binds the active monitor and hardware. On the same system both output paths returned (959, 540), (672, 378) and (1247, 701) for the corresponding target pixels. The test used known digitizer coordinates, actual Windows hover injection and physical cursor readback. Click events, the physical pen and mixed-DPI multi-monitor configurations were not tested in this run.

To repeat, build the optional pointer_check target and launch build/pointer_check.exe on an idle desktop with the receiver disconnected. It briefly shows a test window, sends mouse and pen hover movements and restores the cursor.
