![SpenUSB — Samsung S Pen for Windows and Linux](assets/spenusb.svg)

<p align="center">
  <a href="https://github.com/Zarkxxs/SpenUSB/releases/tag/v0.1.0-experimental"><strong>Download the experimental release</strong></a>
  &nbsp; · &nbsp; <a href="EXPERIMENTAL.md">Setup &amp; troubleshooting</a>
  &nbsp; · &nbsp; <a href="BUILD.md">Build from source</a>
</p>

Use a Samsung tablet as a wired graphics tablet. SpenUSB reads S Pen events over USB with Android Debug Bridge (ADB). No root or Android app is required.

| Platform | Download | Test status |
| --- | --- | --- |
| Windows x64 | [Portable ZIP](https://github.com/Zarkxxs/SpenUSB/releases/download/v0.1.0-experimental/SpenUSB-experimental-Windows-x64.zip) | Tested with a Galaxy Tab S9 FE (SM-X510) |
| Linux x86-64 | [AppImage](https://github.com/Zarkxxs/SpenUSB/releases/download/v0.1.0-experimental/SpenUSB-experimental-x86_64.AppImage) | Cross-built and packaged. Desktop testing pending |

## Get started

1. Install [Android Platform Tools](https://developer.android.com/tools/releases/platform-tools) and make sure `adb` is on your PATH.
2. Enable **USB debugging** on the tablet, connect a USB data cable and authorize your computer. Keep the tablet awake.
3. On Windows, extract the ZIP and open **SpenUSB.exe**. On Linux, [check the prerequisites](EXPERIMENTAL.md#linux) before launching the AppImage.
4. Select **Test** or **Test USB**. Start with **Measure only** to check pen activity before controlling the cursor.

## Live input and CSV logging

For everyday gaming and writing, use **Live input** and leave **CSV off**. On Linux, leave **Measure only** unchecked.

| Setting | What it does |
| --- | --- |
| **Live input** | Lets the S Pen control the cursor or draw using your selected profile. |
| **Measure only** | Reads pen events without moving the cursor, clicking or drawing. |
| **CSV on** (Windows) | Saves timing data for troubleshooting in both Live input and Measure only. |

Choose these settings before connecting. On Windows, the button shows the current mode. Click it to switch between **Live input** and **Measure only**. If you're already connected, disconnect first.

After a logged session, open **Profiles folder** to find `spen.csv`. It contains Android event timestamps, Windows arrival timestamps, processing times and the active mode for up to 250,000 reports. It excludes pen coordinates and screenshots. Each logged session with data replaces the previous file, so rename it first if you want to compare runs.

## Choose a profile

**Gaming** maps pen hover to an absolute mouse position. Resize the active area, lock it to the display aspect ratio and leave tip clicks off if you use keyboard tapping.

**Writing** sends pen input with pressure and supported tilt. Adjust the pressure curve and test a stroke in your drawing app.

Each tablet keeps its own pair of profiles. To see the mapped area on the tablet, choose **Active outline**, connect and tap the page with a finger for fullscreen. The cross marks the center of the selected area.

## Compatibility

Other Samsung devices need a dedicated pen input device that ADB can read. See the [hardware measurements](BENCHMARKS.md) for what has been verified.

Testing another model? Disconnect and select **Share report** to review the hardware summary. You decide whether to paste it into a [GitHub issue](https://github.com/Zarkxxs/SpenUSB/issues). Keep raw logs and profiles private.

[MIT license](LICENSE) · [Third-party notices](NOTICES.md)
