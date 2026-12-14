# Building and running the Widget Factory

[Downloads](https://github.com/ABC-Valarus/FeatherGUI/releases/latest) include
the ready-to-run demos. The Windows and Android builds are for testing, not
store distribution. For the safest local build, compile the tagged source.

## Desktop

Install CMake 3.21+ and a C99 compiler. On Windows use MinGW-w64 and Ninja
(`-G Ninja`). On Debian/Ubuntu install `build-essential cmake libx11-dev`.
Linux needs a 24-bit TrueColor X server or XWayland. On macOS use Xcode
Command Line Tools, CMake and the built-in Cocoa frameworks.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFEATHERGUI_SHARED=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix package
```

Run `package/bin/widget_factory` (Windows: `package\bin\widget_factory.exe`).
The executable statically links the widget library. To build just the core,
add `-DFEATHERGUI_FACTORY=OFF -DBUILD_TESTING=OFF` at configure time.
Use `-DFEATHERGUI_SHARED=OFF` if you don't need a shared library.

- **Tab / Shift+Tab** moves focus. Use arrows to navigate or adjust values,
  Control+arrows for forced navigation, and Enter or Space to activate.
- **Drag** to mark text, hold Shift with arrows to extend, or use Control+A
  (Command+A on Mac). The list selects rows; edit them in the form.
- **Scroll** the list or mixer with the wheel, trackpad or scroll thumb.
- **Play** starts the waveform timer. With playback stopped the demo waits
  for input or an operating-system redraw request.

The native tests use a hidden window or off-screen target. To include
X11 presentation tests on a headless Linux machine, run **both** configure
and CTest under `xvfb-run -a`. Use `build/test_factory --snapshot demo.ppm`
and `build/test_psp --snapshot psp.ppm` to export the rendered layouts.

### Drawing benchmark

Run `build/test_factory --bench` in a Release build. Each row uses the same
580 × 428 layout and built-in font. The test counts driver callbacks on a
separate frame, then times 1,000 full redraws into memory without counting,
window presentation or display transfers.

| Callbacks available besides putpixel | Drawing calls per frame | Example time per frame |
| --- | ---: | ---: |
| None | 392,031 | 875 µs |
| Line | 20,428 | 134 µs |
| Fill | 19,037 | 128 µs |
| Line, fill and erase | 19,037 | 131 µs |

These are medians of three local Windows x64 runs with MinGW GCC 15.2.
This compares **backend choices**, not versions. The v1.0 desktop factory
already supplied a fast fill. On this memory-backed display, fill alone
was as effective as separate hooks. On a device with different setup or
transfer costs, measure the options and supply only the ones that help.
In normal use only dirty regions are redrawn. Idle frames issue zero calls.

## PSP

Run `bash psp/build.sh` with PSPSDK on Linux or a Linux shell under Windows.
Set `PSPDEV` if needed; the default is `$HOME/pspdev`. The output is
`dist/PSP/GAME/FeatherGUI/EBOOT.PBP`. Copy the supplied PSP folder to the
memory-stick root of a homebrew-capable PSP. In PPSSPP, open the standalone
EBOOT.PBP or install the folder inside the configured memory stick.

L/R cycle focus. The dark and amber outline marks the focused control,
including the whole slider track. The mixer scrolls to reveal the complete
focused row. Arrows or the analog stick navigate or adjust the current
control. Triangle + direction forces spatial navigation; Select + direction
also works outside editors. Cross activates. Start toggles preview playback.
Circle stops the preview outside text fields. Use HOME to exit.

In an editor, Square + direction extends the selection. **Select** selects
all. Tap **Circle** to erase the selection or the preceding character.
Hold Circle for half a second to start erasing whole words to the left,
one every fifth of a second. Release to stop. Select then Circle clears
the field even when the caret is at the beginning.

Cross opens the on-screen keyboard without covering the editor. Move with
arrows, type with Cross, change character pages with Triangle and move the
caret with L/R. Select still selects all. **Square** now handles both tap
and hold erasing. Circle closes the keyboard without deleting anything.

The PSP host uses the native 480 × 272 display, not SDL. It peeks at
the current pad state and waits once per display refresh. Idle scans do
not repaint or swap video pages. When something changes, only the changed
rows and columns are copied from the cached working image into the hidden
page. After the swap, the same rectangles repair the retired page.
The host test simulates pad scans and both video pages, not hardware timing.

## Android

Open PowerShell on Windows with JDK 17, Android SDK platform 35 or newer,
build tools 35+ and NDK r28+ installed. Run `./android/build.ps1` from the
repository root. Optional parameters: `-Sdk <path>` and `-Ndk <path>`.
It uses the SDK's own packaging tools, not Gradle.

```sh
adb install -r build/android/FeatherGUI.apk
adb shell am start -n com.abcvalarus.feathergui/.Factory
```

The demo targets Android 6.0 and up and includes arm64-v8a, armeabi-v7a and
x86_64. Tap a text field for the keyboard. Use the narrow scrollbar thumbs
to scroll. Touch positions are mapped to the same 580 × 428 canvas as the
desktop version. Only dirty pixels are copied to the Android bitmap; Android
controls final composition and scaling. The app asks for no permissions.

The build script creates a local test certificate in `build/android`.
Do not use it to sign production apps. Locally rebuilt and downloaded APKs
can have different signatures: uninstall the demo before switching between them.

![Android emulator running the Voice clarity preset](android.png)

## Arduino-sized targets

With AVR GCC and avr-libc installed, run `bash tests/avr.sh`. This compiles,
links and reports the footprint of a 128 × 128 sample which exercises
every widget type without a framebuffer. It is not a display driver or a
flashable touchscreen demo. Supply the board's display and input functions,
then check stack usage and bus throughput on the actual device.
