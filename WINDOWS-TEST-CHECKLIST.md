# Penicillin Windows acceptance checklist — 1.6.0

This is a manual plan, not a passing-results record. See `VALIDATION.md` for executed checks. Use a new folder with `--profile`; add `--no-hotkeys` when testing beside another version. To test global shortcuts, close the other instance and omit that switch. Keep real recovery files intact.

## Penicillin branding and migration

- [ ] Check Penicillin.exe, window titles, About/Help text, taskbar icon and executable version resources show the new name/logo.
- [ ] In an isolated migration fixture, confirm an absent Penicillin profile receives a complete copy of the legacy profile and the original stays unchanged.
- [ ] Confirm an existing Penicillin profile takes precedence without merging or overwriting files from the legacy profile.
- [ ] Confirm a failed migration stops startup and cannot publish a partial target; explicit `--profile` skips default-profile migration.
- [ ] With isolated fixture paths, confirm equivalent explicit-profile spellings use compatible locks and explicit paths naming either default folder are rejected.
- [ ] Open existing `.bzink` and library drawings, preserving BZINK 1–4 data and tool preferences.

## Desktop and writing

- [ ] Draw, return to Mouse, and click/scroll/play video underneath with visible ink.
- [ ] Show/hide preserves the drawing; choosing Pen restores it.
- [ ] Write slow curves, fast Persian text, dots, corners, and loops with both mouse and physical pen.
- [ ] Check thin/thick edges and input alignment on light/dark backgrounds at 100%, 150%, and 200% scaling.
- [ ] Test hover/down/up, leaving the screen, capture interruption, and promoted mouse events: no duplicate strokes or stuck state.
- [ ] Fill a long page, then continue writing/erasing and assess delay.
- [ ] Record tablet model, official driver version, Windows Ink setting, resolution/scaling, and Windows build.

## Tools and history

- [ ] Shapes work in each drag direction and at zero length.
- [ ] Highlights are translucent and separate overlaps darken naturally.
- [ ] Double-click Laser and set Clear after idle to 0.5, 2 and 30 seconds. Verify the last lift starts the timer, drawing again restarts it, and all marks clear together. Check persistence after restart and exclusion from history, saves and exports.
- [ ] A continuous whole-stroke erase is one Undo step. Clear, Undo, and Redo restore expected states.
- [ ] White/dark boards disappear in Mouse and return on selecting a drawing tool.

## Toolbar and shortcuts

- [ ] Move/collapse/restart; position, collapse, width, and favorites restore.
- [ ] Toolbar, panel, tooltips, editor, and hit targets fit short/high-DPI work areas.
- [ ] Assign Ctrl/Alt combinations or function keys to tools, Save, visibility and Copy image. Trigger while another app has focus.
- [ ] Tooltip labels and persisted assignments update. Clear/reset work.
- [ ] Assign E to the eraser and Shift+E to another action. Test both while drawing, hold to check repeat suppression and restart to check persistence. Type in the calculator, a name field and another application without triggering either shortcut.
- [ ] Check that duplicate assignments and occupied global shortcuts preserve the previous setting.
- [ ] Ctrl+Alt+Esc returns to Mouse; startup shortcut conflicts leave the UI usable.
- [ ] Editor/file/color dialogs remain usable without drawing through them.

## Files, recovery, and export

- [ ] Save new/edit/Save again without a picker. Save as chooses a new path. Open is undoable.
- [ ] Open v1/v2/v3/v4 fixtures, preserving color, alpha, position, width, pressure, polylines, patterns, endpoint markers and nib style.
- [ ] Invalid/oversized imports preserve the drawing.
- [ ] Screen PNG and clipboard omit UI/laser and include the screen or active board plus ink.
- [ ] Ink PNG has transparent background and correct antialiased edges/highlight alpha.
- [ ] Export while hidden still includes committed ink.
- [ ] Cancel dialogs; test read-only destinations and clipboard contention; app stays usable.
- [ ] Restart after idle/clean exit restores recovery/settings. Test corrupt recovery and write failures only with isolated data.
- [ ] Second instance is rejected and exit releases shortcuts.

## Selection, math and writing interactions

- [ ] Double-click each writing tool; change width/opacity, Save, restart, and confirm independence. Cancel changes nothing.
- [ ] Laser color remains independent of palette color. Highlighter uses the shared palette color.
- [ ] Test Pen pressure on actual Windows Ink hardware, including minimum/maximum pressure and missing-pressure fallback.
- [ ] Lasso enclosed and touched strokes; move, corner-resize, rotate, Shift-snap, recolor, delete, and Undo each operation.
- [ ] Save a Persian-named selection; restart, inspect its thumbnail, and insert a centered selected copy.
- [ ] Graph x^2, sin(x), sqrt(x), and 1/x with different x/y ranges and DEG/RAD; inspect discontinuities and inserted axes.
- [ ] Calculate scientific expressions, reuse Ans, switch DEG/RAD, and copy the result.
- [ ] During active Pen input, hold the configured Clear binding for one second to straighten; test a dot, short press, and reassigned shortcut. Outside drawing, Clear remains undoable.
- [ ] Line/Arrow live angles match right/up/left/down and Shift 15-degree snapping.

## Drawing, solving and tool preferences in 1.6

- [ ] Hold the tip down at the end of a wobbly Pen stroke. Verify the stroke straightens after three stationary seconds, its endpoint moves until lift and the next stroke is freehand. Test early lift, continued motion, jitter and a stationary dot.
- [ ] Toggle Magnetic snapping in Line settings. Test each end near line and arrow endpoints, circle rims and rectangle or square edges. From outside a circle, approach both tangent points and check that each contact radius is perpendicular to the line. Check the ring, dragging away, Shift interaction and persistence.
- [ ] Single-click Shapes for the menu and double-click for settings. Test Circle, Square, Rectangle and f(x), all seven outline patterns, width and opacity. Check preview, Cancel, save, reopen, export, erasing and Lasso resizing.
- [ ] Plot a dashed parabola with axes, check the selected styling on the curve and thin solid axes, then re-open the saved drawing.
- [ ] In Calculator → Quadratic..., test coefficients (1, -3, 2), (1, -2, 1), (1, 0, 1), (0, 2, -4), (0, 0, 0) and (0, 0, 1). Check real, repeated, complex, linear, infinite and no-solution results. Edit coefficients and test invalid input, Copy results and return to the calculator.
- [ ] Start with earlier tools-v15.txt and tools-v14.txt profiles separately. Confirm settings migrate, tools-v16.txt is written and changes survive restart.

## Toolbar and visual styles

- [ ] Check that 17 actions form one vertical column. Open f(x) from Shapes and verify Library, Calculator, Board and Clear are directly available. Drag the toolbar and verify restart retains placement.
- [ ] Move the pointer repeatedly across tools/colors and switch tools rapidly; no partial white toolbar flashes should appear.
- [ ] Repeat hover/selection, expose/cover, move, collapse/expand and tooltip checks at 100%, 150% and 200% scaling.
- [ ] Double-click Pen, Highlighter, Laser, Line, Arrow and Shapes and verify each live preview. Check that Save applies edits, and Cancel or closing discards them.
- [ ] Enter fractional width/opacity; reopen and Save without edits, confirming no precision change.
- [ ] Compare round and flat nib strokes across directions and angles; combine flat nib with physical pen pressure.
- [ ] Draw all seven line patterns at multiple widths, then save/reopen/export, select/rotate and erase them.
- [ ] Choose Arrow Start, Line and End independently, including reversed/open/filled heads, bars/slashes, square, circle and None. Test dropdown mouse/keyboard use and the default legacy arrow.
- [ ] Read calculator results, use all keypad groups, select DEG/RAD, reuse Ans, press Enter and copy a result.
- [ ] Edit graph expressions/ranges and observe live preview; toggle Auto/Manual Y and Axes, then Add graph. Invalid input must not insert stale data.
- [ ] Check settings/calculator/graph labels, focus, Tab order, dropdowns and controls at 100%, 150%, 200% scaling and small work areas.

Only the primary monitor is supported. Protected video, secure desktop, and exclusive fullscreen depend on Windows and the underlying application. Pressure support needs real hardware acceptance; tilt, pen side buttons, partial erasing, and multipage documents are outside this version.
