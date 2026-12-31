# Penicillin 1.6.0 validation

## Windows release

The tested portable executable is `Penicillin.exe` (2,525,696 bytes). Its SHA-256 is `e456e5f09b84fad9527e280f60b9c1c79d994794d90992f30bc881f87246ae8b`.

The build used llvm-mingw 20261020 with Clang 23.1.4 targeting Windows x64, C++17 and the Windows 10 APIs. The flags included `-O2 -Wall -Wextra -Wpedantic -Werror -static`. Inspection of the executable confirmed the AMD64 Windows GUI subsystem, product name Penicillin, version 1.6.0, original filename Penicillin.exe and imports from Windows libraries and the Universal CRT. No separate MinGW runtime is required.

## Automated tests

Running `./build-local.ps1 -BuildDirectory build-final` passed all 18 C++ test programs and the Python layout suite. The layout tests checked 44 panel controls, 30 expanded toolbar controls and one collapsed control across six DPI scales.

- Drawing tests checked conversion at 3,000 ms, no early conversion at 2,999 ms, movement restarting the timer, tolerance of small jitter, preservation of a dot and closed stroke, cancellation on lift, endpoint adjustment, undo and the existing one-second Clear hold.
- Snapping tests covered the disabled state, line and arrow endpoints, rectangle edges, circle projections, both tangent directions, the proximity boundary, detaching and committing the final coordinates.
- Shortcut tests covered local single keys and Shift combinations, global hotkey registration, text field handling, repeat suppression, assignment conflicts and persistence.
- Native settings tests covered shape choices, all seven patterns, independent tool settings, live previews, laser idle limits, Save and Cancel. Migration tests checked that earlier line and arrow widths survive the upgrade.
- Math tests covered real, repeated and complex roots, linear and degenerate cases, numerical extremes, invalid input, Persian digits and insertion of styled function plots. Solver controls were tested at four DPI scales.
- Regression tests also exercised profile migration and locking, library metadata, recovery and drawing files, PNG transparency, lasso transforms, hit testing, native rasterization, cursor handling and buffered toolbar painting.

## Executable and artwork checks

The release executable was launched on a separate Windows desktop with a fresh test profile. Synthetic messages sent only to that instance exercised the Pen and Eraser keys, a real-time 3.25-second pause, recovery readback, double-click settings, a dotted circle, tangent snapping, a 6.5-second laser delay, a dotted graph from Shapes and the calculator's Quadratic dialog. For x² − 3x + 2 = 0 the dialog displayed roots 1 and 2. The program exited normally.

An offscreen rendering check verified the 1.6.0 manifest and pixel equality between the source icon and the ten compiled icon sizes from 16 to 256 px. Expanded and collapsed renders of the toolbar were inspected at 96 and 144 DPI. The supplied logo remains unchanged.

## Limits of this validation

The desktop check used software-generated input. Physical stylus pressure, driver behavior, real pen jitter, interaction with other applications, clipboard contents and screen capture on a live desktop still need manual verification. See `WINDOWS-TEST-CHECKLIST.md` for the manual checks.

Settings are written as `tools-v16.txt` (BZTOOLS 3), with fallback to version 1.5 and 1.4 preferences. Drawing files use the existing BZINK 1–4 formats.
