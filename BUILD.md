# Building SpenUSB

Use CMake 3.20 or newer and a C++20 compiler. The desktop apps expect [Android Platform Tools](https://developer.android.com/tools/releases/platform-tools) on PATH at runtime.

## Windows x64

The Windows build uses MinGW-w64. Run these commands in PowerShell from the repository root.

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --prefix portable
.\portable\SpenUSB.exe
```

The GUI and CLI run independently. Close one before starting the other. To inspect a connected tablet without moving the cursor, run `.\portable\spen.exe --probe`. Use `--help` for the other options.

## Linux x86-64

Install a C++20 compiler, Linux headers including `linux/uinput.h`, Python 3.9 or newer and Tk. See [Linux setup](EXPERIMENTAL.md#linux) for input permissions.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build --prefix portable
python3 portable/app.py
```

### AppImage

The prerelease uses a static engine cross-compiled with Zig 0.13.0. Place the official [AppImage runtime](https://github.com/AppImage/type2-runtime/releases/tag/continuous) at `build/runtime-x86_64`. The packaging script checks its SHA-256 against a pinned digest. Upstream continuous builds change, so review the runtime before changing the pin.

```sh
mkdir -p build
zig c++ -std=c++20 -target x86_64-linux-musl -static -O2 -s linux/bridge.cpp -o build/spen-linux
python3 linux/package.py
```

## Testing

CTest covers device discovery, report framing, profile serialization, coordinate transforms, report privacy and the local outline server. The following Windows checks require an interactive desktop and are excluded from the default build.

| Target | What happens |
| --- | --- |
| `pointer_check` | Briefly moves the pointer over a test window using mouse and pen hover, then restores it. |
| `center_check` | Opens a temporary fullscreen guide on the connected tablet and measures physical pen taps against the selected monitor center. |

Build either with `cmake --build build --target pointer_check` or `cmake --build build --target center_check`. Close any active receiver first.

The SM-X510 developer benchmark in `tools/measure.py` records timing locally. Its optional `--helper` flag deploys a temporary ARM64 executable. Use it only with the device owner's permission. Neither the helper nor raw recordings are included in release binaries.

See [benchmark methodology and limitations](BENCHMARKS.md).
