# Penicillin changelog

## 1.6.0

- Straighten a freehand Pen stroke by pausing for three seconds before lifting. Keep the one-second Clear shortcut as an alternative.
- Add optional magnetic snapping for Line starts and ends near line and arrow endpoints, circles and square or rectangle edges.
- Allow single keys and Shift-only combinations in Penicillin. Preserve global Ctrl/Alt and function-key shortcuts.
- Group f(x) under Shapes on the 17-button toolbar. Add a double-click editor for the shape or graph, width, opacity and seven outline patterns.
- Make the Laser idle delay adjustable from 0.5 to 30 seconds, with a default of two seconds.
- Add a quadratic solver to the scientific calculator with real, repeated and complex roots, linear and degenerate cases and copyable results.
- Save tool preferences in `tools-v16.txt` (BZTOOLS 3), with migration from `tools-v15.txt` and `tools-v14.txt`.

## 1.5.2 — 2026-10-22

- Rename the application/project/executable to Penicillin and apply the supplied logo to the app icon, interface and README.
- Use `%LOCALAPPDATA%\Penicillin` for the default profile, with staged automatic copying from the legacy profile only when the new folder does not exist; keep the original profile untouched.
- Retain `.bzink` files, BZINK 1–4 compatibility and existing tool-settings/library formats.
- Update build targets, release documentation and repository ignore rules for the Penicillin project.

The entries below describe earlier releases under the project name bzinibzbzini.

## 1.5.1 — 2026-10-22

- Place all 18 tool/action buttons in one vertical column.
- Fix partial white toolbar flashes during hover/selection by composing a complete offscreen frame and presenting it in one operation.
- Add native repaint regression coverage alongside the updated single-column geometry checks.

## 1.5.0 — 2026-10-22

- Replace the narrow strip with a grouped two-column toolbar and direct graph, library, calculator, Line and Arrow actions.
- Restyle tool settings with light cards, teal controls, visual choices and live stroke previews.
- Add a flat fountain/calligraphy nib with an adjustable angle, alongside the round Pen and optional pressure response.
- Give Line and Arrow independent width/opacity settings and double-click editors.
- Add seven line patterns: solid, dashed, dotted, dash-dot, long dash, dash-dot-dot and wave.
- Give Arrow three independent visual pickers for start marker, line pattern and end marker, including filled/open/reversed heads, slash/bar/backslash, square, circle and none.
- Restyle the scientific calculator with a grouped keypad, clear result display and DEG/RAD controls; add a live graph preview and clearer axis/range choices.
- Save styles in BZINK 4 while retaining BZINK 1–3 reading and older format writing when the drawing needs no newer fields.
- Persist five independent tools in BZTOOLS 2 (`tools-v15.txt`), with migration from the old three-tool settings.
- Add hidden native control/painting/lifecycle tests for settings, calculator and graph dialogs; retain exact unedited fractional settings and atomic Save/Cancel behavior.
- Give explicitly selected test profiles separate instance locks; add `--no-hotkeys` for isolated development checks.

## 1.4.0 — 2026-10-21

- Add formula plotting with x/y limits, axes, angle mode, and selectable graph insertion.
- Add lasso selection, movement, uniform resizing, rotation/snapping, recoloring with preserved alpha, and undoable deletion.
- Add named local drawing-library entries, Unicode names, thumbnail previews, and centered insertion.
- Add a scientific expression calculator with DEG/RAD, Ans, and result copying.
- Give Pen/Highlighter/Laser independent width and opacity; add optional Pen pressure and independent Laser color.
- Open settings by double-clicking the corresponding tool or from More.
- Clear the entire Laser session after two seconds idle.
- Hold the current Clear shortcut for one second during active Pen input to straighten the stroke; short presses during writing are ignored.
- Display line/arrow angle and support Shift snapping in 15-degree increments.
- Add BZINK 3 pressure/polyline serialization while retaining v1/v2 reading.
- Persist tool settings separately, bound/validate library imports, and keep temporary test files within the build folder.

## 1.3.0 — 2026-10-21

- Smooth freehand geometry, rounded ends, antialiased edges, and chronological Windows Ink movement history.
- Cache completed ink, queue active rendering, and cache eraser bounds.
- Keep ink visible with click-through Mouse mode; separate show/hide action.
- Add translucent Highlighter, Arrow, temporary fading Laser, and light/dark boards.
- Write BZINK 2 for new persistent tools; preserve v1 reading and v1 writing for older tools.
- Refresh toolbar/panel; show active tool/width and disabled Undo/Redo states.
- DPI-aware work-area fitting; persist toolbar position and collapse state.
- Editable shortcuts with conflict checks, clear/reset, and atomic persistence.
- Quick Save, Save as, transparent ink PNG, clipboard export, and separate test profiles.
- Execute grouped Undo tests; add new-tool/compatibility/eraser-cache, smooth raster, and shortcut tests; validate layout at six DPI scales.
- Portable LLVM build script, automatic test discovery, versioned resources, verified official llvm-mingw 20261020 / Clang 23.1.4 build with warnings as errors.

Physical tablet acceptance remains pending. Pressure, pen side-button behavior, partial erasing, selection/moving, multiple pages, and secondary-monitor annotation are outside this release.

## Earlier supplied versions

v1.2.0 introduced tool-shaped DPI-aware cursors and native cursor resource tests. v1.1 provided the compact toolbar. The supplied v1.2 source already included editable drawings, Undo/Redo, favorites, recovery, screen PNG, and basic shapes.
